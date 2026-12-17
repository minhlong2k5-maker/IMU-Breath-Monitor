#pragma once
// Ghi nối tiếp một file log NHIPnnnn.CSV vào thư mục gốc của thẻ FAT16/FAT32. C++ thuần, test bằng tools/test_fat.cpp.
// Chỉ tạo file mới và ghi thêm vào đó, không sửa hay xóa file có sẵn. Mất điện thì mất phần sau lần sync() gần nhất.
#include <stdint.h>
#include <string.h>

class FatLog {
public:
  using Io = bool (*)(uint32_t sector, uint8_t *buf, bool write);   // đọc/ghi một sector 512 byte

  // Nhận thẻ và tạo file mới có số lớn hơn mọi file cũ. nullptr = được, khác = nguyên nhân
  const char *create(Io io)
  {
    *this = FatLog();
    io_ = io;
    const char *err = mount();
    if (!err) err = newEntry();
    ok_ = !err;
    return err;
  }

  bool ok() const { return ok_; }            // false sau bất kỳ lỗi thẻ nào; gọi lại create()
  int number() const { return number_; }
  uint32_t size() const { return size_; }

  void put(uint8_t c)
  {
    if (!ok_) return;
    data_[size_++ % 512] = c;
    if (size_ % 512 == 0) ok_ = writeData(size_ - 512);
  }

  bool sync()                                // sau lệnh này rút thẻ hay mất điện đều giữ được dữ liệu
  {
    if (!ok_) return false;
    if (size_ % 512) ok_ = writeData(size_ / 512 * 512);
    ok_ = ok_ && load(dirSector_);           // load() đẩy bảng FAT xuống thẻ trước, rồi mới sửa kích thước file
    if (!ok_) return false;
    uint8_t *e = meta_ + dirOffset_;
    put16(e + 20, first_ >> 16);
    put16(e + 26, first_);
    put32(e + 28, size_);
    dirty_ = true;
    return ok_ = flush();
  }

private:
  static uint16_t get16(const uint8_t *p) { return p[0] | p[1] << 8; }
  static uint32_t get32(const uint8_t *p) { return get16(p) | (uint32_t)get16(p + 2) << 16; }
  static void put16(uint8_t *p, uint32_t v) { p[0] = v; p[1] = v >> 8; }
  static void put32(uint8_t *p, uint32_t v) { put16(p, v); put16(p + 2, v >> 16); }

  // Một sector bảng FAT / thư mục giữ trong RAM
  bool flush()
  {
    if (!dirty_) return true;
    dirty_ = false;
    if (!io_(metaAt_, meta_, true)) return false;
    if (metaAt_ >= fat_ && metaAt_ < fat_ + fatSize_)
      for (int i = 1; i < fats_; i++) if (!io_(metaAt_ + i * fatSize_, meta_, true)) return false;
    return true;
  }
  bool load(uint32_t sector)
  {
    if (sector == metaAt_) return true;
    if (!flush()) return false;
    metaAt_ = 0xFFFFFFFF;
    if (!io_(sector, meta_, false)) return false;
    metaAt_ = sector;
    return true;
  }

  const char *mount()
  {
    static const char *const READ = "doc the loi";
    uint32_t part = 0;
    if (!load(0)) return READ;
    if (get16(meta_ + 510) != 0xAA55) return "the chua dinh dang";
    if (!isBoot()) {                         // sector 0 là bảng phân vùng: lấy phân vùng đầu
      part = get32(meta_ + 0x1BE + 8);
      if (!part) return "the khong co phan vung";
      if (!load(part)) return READ;
    }
    if (!memcmp(meta_ + 3, "EXFAT", 5)) return "the exFAT: dinh dang lai FAT32";
    if (!isBoot()) return "khong phai FAT16/FAT32";
    perCluster_ = meta_[13];
    fats_ = meta_[16];
    const uint32_t rootEntries = get16(meta_ + 17);
    fatSize_ = get16(meta_ + 22) ? get16(meta_ + 22) : get32(meta_ + 36);
    const uint32_t total = get16(meta_ + 19) ? get16(meta_ + 19) : get32(meta_ + 32);
    fat_ = part + get16(meta_ + 14);
    rootAt_ = fat_ + fats_ * fatSize_;
    rootSectors_ = (rootEntries * 32 + 511) / 512;
    data0_ = rootAt_ + rootSectors_;
    if (!fats_ || !fatSize_ || total <= data0_ - part) return "thong so FAT sai";
    clusters_ = (total - (data0_ - part)) / perCluster_;
    if (clusters_ < 4085) return "FAT12 khong ho tro";
    fat32_ = clusters_ >= 65525;
    next_ = 2;
    if (!fat32_) return nullptr;
    if (meta_[40] & 0x80) return "FAT32 tat ban sao, khong ho tro";
    rootCluster_ = get32(meta_ + 44);
    // FSInfo: lấy gợi ý chỗ trống, và báo "chưa biết còn bao nhiêu" để máy tính tự đếm lại
    const uint32_t info = get16(meta_ + 48);
    if (!info || info == 0xFFFF) return nullptr;
    if (!load(part + info)) return READ;
    if (get32(meta_ + 484) != 0x61417272) return nullptr;
    const uint32_t hint = get32(meta_ + 492);
    if (hint >= 2 && hint < clusters_ + 2) next_ = hint;
    put32(meta_ + 488, 0xFFFFFFFF);
    dirty_ = true;
    return nullptr;
  }
  bool isBoot() const
  {
    const uint8_t s = meta_[13];
    return (meta_[0] == 0xEB || meta_[0] == 0xE9) && (!memcmp(meta_ + 3, "EXFAT", 5) || (get16(meta_ + 11) == 512 && s && !(s & (s - 1))));
  }

  bool getFat(uint32_t c, uint32_t &v)
  {
    if (!load(fat_ + c / (fat32_ ? 128 : 256))) return false;
    v = fat32_ ? get32(meta_ + c % 128 * 4) & 0x0FFFFFFF : get16(meta_ + c % 256 * 2);
    return true;
  }
  bool setFat(uint32_t c, uint32_t v)
  {
    uint32_t old;
    if (!getFat(c, old)) return false;
    if (fat32_) {
      uint8_t *p = meta_ + c % 128 * 4;
      put32(p, (get32(p) & 0xF0000000) | v);  // 4 bit cao của FAT32 phải giữ nguyên
    } else put16(meta_ + c % 256 * 2, v);
    return dirty_ = true;
  }
  bool extend()                               // thêm một cluster vào cuối file
  {
    for (uint32_t i = 0; i < clusters_; i++) {
      const uint32_t c = 2 + (next_ - 2 + i) % clusters_;
      uint32_t v;
      if (!getFat(c, v)) return false;
      if (v) continue;
      if (!setFat(c, fat32_ ? 0x0FFFFFFF : 0xFFFF) || (cluster_ && !setFat(cluster_, c))) return false;
      if (!first_) first_ = c;
      cluster_ = c;
      next_ = c + 1;
      return true;
    }
    return false;                             // thẻ đầy
  }
  bool writeData(uint32_t from)               // sector chứa byte thứ from của file
  {
    const uint32_t s = from / 512, inCluster = s % perCluster_;
    if (s != lastSector_ && inCluster == 0 && !extend()) return false;
    lastSector_ = s;
    return io_(data0_ + (cluster_ - 2) * perCluster_ + inCluster, data_, true);
  }

  const char *newEntry()
  {
    int top = 0;
    bool free = false;
    uint32_t c = rootCluster_;
    for (uint32_t s = 0, guard = 0; guard < 65536; s++, guard++) {
      uint32_t at = rootAt_ + s;
      if (fat32_) {
        if (s == perCluster_) {
          if (!getFat(c, c)) return "doc the loi";
          s = 0;
        }
        if (c < 2 || c >= clusters_ + 2) break;   // hết chuỗi cluster của thư mục gốc
        at = data0_ + (c - 2) * perCluster_ + s;
      } else if (s == rootSectors_) break;
      if (!load(at)) return "doc the loi";
      for (int o = 0; o < 512; o += 32) {
        const uint8_t *e = meta_ + o;
        if ((e[0] == 0 || e[0] == 0xE5) && !free) {
          free = true;
          dirSector_ = at;
          dirOffset_ = o;
        }
        if (e[0] == 0) { guard = 65536; break; }  // từ đây trở đi chưa dùng
        if (memcmp(e, "NHIP", 4) || memcmp(e + 8, "CSV", 3)) continue;
        int n = 0;
        for (int i = 4; i < 8; i++) n = e[i] >= '0' && e[i] <= '9' ? n * 10 + e[i] - '0' : -100000;
        if (n > top) top = n;
      }
    }
    if (!free) return "thu muc goc day, xoa bot file";
    if (top >= 9999) return "het so file, xoa file NHIP cu";
    if (!load(dirSector_)) return "doc the loi";
    number_ = top + 1;
    uint8_t *e = meta_ + dirOffset_;
    memset(e, 0, 32);
    memcpy(e, "NHIP0000CSV", 11);
    for (int i = 7, n = number_; i > 3; i--, n /= 10) e[i] = '0' + n % 10;
    e[11] = 0x20;
    put16(e + 16, 0x0021);                    // mạch không có đồng hồ lịch: ghi ngày 1/1/1980
    put16(e + 18, 0x0021);
    put16(e + 24, 0x0021);
    dirty_ = true;
    return flush() ? nullptr : "ghi the loi (the khoa?)";
  }

  Io io_ = nullptr;
  uint8_t meta_[512] = {}, data_[512] = {};
  uint32_t metaAt_ = 0xFFFFFFFF, fat_ = 0, fatSize_ = 0, rootAt_ = 0, rootSectors_ = 0, rootCluster_ = 0, data0_ = 0, clusters_ = 0;
  uint32_t perCluster_ = 1, next_ = 2, first_ = 0, cluster_ = 0, size_ = 0, lastSector_ = 0xFFFFFFFF, dirSector_ = 0, dirOffset_ = 0;
  int number_ = 0, fats_ = 0;
  bool fat32_ = false, dirty_ = false, ok_ = false;
};
