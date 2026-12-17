// Ghi log vào thẻ giả lập trong RAM rồi đọc lại bằng bộ đọc FAT viết riêng (không dùng chung code với fat_log.h).
// logs/test_fat.exe <thư mục>: ghi thêm các ảnh thẻ ra file để mount thử bằng Linux.
#include <algorithm>
#include <stdio.h>
#include <string>
#include <vector>
#include "fat_log.h"
using Bytes = std::vector<uint8_t>;
static int bad = 0;
static void check(bool ok, const std::string &n) { if (!ok) bad++; printf("%s %s\n", ok ? "ok " : "SAI", n.c_str()); }

static Bytes disk;
static long budget = -1;                      // số lần ghi còn được phép; hết = mất điện / rút thẻ
static bool io(uint32_t s, uint8_t *b, bool wr)
{
  if ((size_t)s * 512 + 512 > disk.size()) return false;
  if (!wr) { memcpy(b, &disk[s * 512ul], 512); return true; }
  if (budget == 0) return false;
  if (budget > 0) budget--;
  memcpy(&disk[s * 512ul], b, 512);
  return true;
}
static uint32_t rd(size_t at, int n) { uint32_t v = 0; while (n--) v = v << 8 | disk[at + n]; return v; }
static void wr(size_t at, uint32_t v, int n) { while (n--) { disk[at++] = v; v >>= 8; } }

static void format(bool f32, uint32_t part, uint32_t sectors, int spc)
{
  disk.assign((part + sectors) * 512ul, 0);
  if (part) { wr(0x1BE + 4, f32 ? 0x0C : 0x06, 1); wr(0x1BE + 8, part, 4); wr(0x1BE + 12, sectors, 4); wr(510, 0xAA55, 2); }
  const size_t b = part * 512ul;
  const uint32_t rsvd = f32 ? 32 : 4, root = f32 ? 0 : 512, fatsz = (sectors / spc + 2) / (f32 ? 128 : 256) + 1;
  memcpy(&disk[b], "\xEB\x58\x90MSDOS5.0", 11);
  wr(b + 11, 512, 2); wr(b + 13, spc, 1); wr(b + 14, rsvd, 2); wr(b + 16, 2, 1); wr(b + 17, root, 2); wr(b + 21, 0xF8, 1);
  wr(b + 24, 63, 2); wr(b + 26, 255, 2); wr(b + 28, part, 4); wr(b + 32, sectors, 4); wr(b + 510, 0xAA55, 2);
  if (f32) {
    wr(b + 36, fatsz, 4); wr(b + 44, 2, 4); wr(b + 48, 1, 2); wr(b + 66, 0x29, 1); memcpy(&disk[b + 82], "FAT32   ", 8);
    wr(b + 512, 0x41615252, 4); wr(b + 512 + 484, 0x61417272, 4); wr(b + 512 + 488, 12345, 4); wr(b + 512 + 492, 3, 4); wr(b + 512 + 510, 0xAA55, 2);
  } else { wr(b + 22, fatsz, 2); wr(b + 38, 0x29, 1); memcpy(&disk[b + 54], "FAT16   ", 8); }
  for (int i = 0; i < 2; i++) {
    const size_t f = b + (rsvd + i * fatsz) * 512ul;
    if (f32) { wr(f, 0x0FFFFFF8, 4); wr(f + 4, 0x0FFFFFFF, 4); wr(f + 8, 0x0FFFFFFF, 4); }
    else { wr(f, 0xFFF8, 2); wr(f + 2, 0xFFFF, 2); }
  }
}

struct Entry { std::string name; uint32_t first, size; size_t at; };
struct Reader {                               // đọc từ đầu theo đặc tả FAT
  uint32_t part, spc, fatsz, root, data, n; bool f32; size_t fat;
  Reader()
  {
    part = disk[0] == 0xEB ? 0 : rd(0x1BE + 8, 4);
    const size_t b = part * 512ul;
    spc = disk[b + 13];
    const uint32_t ents = rd(b + 17, 2);
    f32 = ents == 0;
    fatsz = f32 ? rd(b + 36, 4) : rd(b + 22, 2);
    fat = b + rd(b + 14, 2) * 512ul;
    root = part + rd(b + 14, 2) + 2 * fatsz;
    data = root + ents / 16;
    n = (part + rd(b + 32, 4) - data) / spc;
  }
  uint32_t next(uint32_t c) const { return f32 ? rd(fat + c * 4ul, 4) & 0x0FFFFFFF : rd(fat + c * 2ul, 2); }
  bool end(uint32_t c) const { return c >= (f32 ? 0x0FFFFFF8u : 0xFFF8u); }
  size_t pos(uint32_t c) const { return (data + (c - 2ul) * spc) * 512ul; }
  bool mirror() const { return std::equal(disk.begin() + fat, disk.begin() + fat + fatsz * 512ul, disk.begin() + fat + fatsz * 512ul); }
  std::vector<Entry> list() const
  {
    std::vector<std::pair<size_t, size_t>> area;
    if (!f32) area.push_back({root * 512ul, data * 512ul});
    else for (uint32_t c = 2; !end(c); c = next(c)) area.push_back({pos(c), pos(c) + spc * 512ul});
    std::vector<Entry> out;
    for (auto &a : area) for (size_t p = a.first; p < a.second; p += 32) {
      if (!disk[p]) return out;
      if (disk[p] != 0xE5) out.push_back({std::string((char *)&disk[p], 11), rd(p + 26, 2) | rd(p + 20, 2) << 16, rd(p + 28, 4), p});
    }
    return out;
  }
  bool read(const Entry &e, std::string &s, std::vector<uint32_t> &used) const   // false = chuỗi cluster hỏng
  {
    s.clear();
    if (!e.first) return e.size == 0;
    for (uint32_t c = e.first; !end(c); c = next(c)) {
      if (c < 2 || c >= n + 2 || used.size() > n) return false;
      used.push_back(c);
      s.append((char *)&disk[pos(c)], spc * 512ul);
    }
    if (s.size() < e.size) return false;
    s.resize(e.size);
    return true;
  }
};

static std::string text(int lines, int seed)
{
  std::string s;
  char b[80];
  for (int i = 0; i < lines; i++) { snprintf(b, sizeof b, "%d,%d.%04d,0.1234,1.0000\r\n", i * 20, seed, i * 37 % 10000); s += b; }
  return s;
}
static void feed(FatLog &f, const std::string &s, size_t syncEvery)
{
  size_t k = 0;
  for (char c : s) { f.put(c); if (++k % syncEvery == 0) f.sync(); }
}
static bool same(const std::vector<std::string> &want)     // mọi file NHIP đúng nội dung, không dùng chung cluster
{
  Reader r;
  std::vector<uint32_t> used;
  size_t k = 0;
  for (auto &e : r.list()) {
    if (e.name.compare(0, 4, "NHIP")) continue;
    std::string s;
    if (!r.read(e, s, used) || k >= want.size() || s != want[k]) return false;
    k++;
  }
  std::sort(used.begin(), used.end());
  return k == want.size() && std::adjacent_find(used.begin(), used.end()) == used.end() && r.mirror();
}

static void save(const char *dir, const char *name)
{
  if (!dir) return;
  FILE *f = fopen((std::string(dir) + "/" + name).c_str(), "wb");
  if (f) { fwrite(disk.data(), 1, disk.size(), f); fclose(f); }
}

int main(int argc, char **argv)
{
  const char *dir = argc > 1 ? argv[1] : nullptr;
  const struct { const char *name; bool f32; uint32_t part, sectors; int spc; } CARD[] = {
    {"fat16", false, 2048, 60000, 4}, {"fat16_khong_phan_vung", false, 0, 60000, 8}, {"fat32", true, 8192, 80000, 1}, {"fat32_khong_phan_vung", true, 0, 540000, 8}};
  for (auto &c : CARD) {
    const std::string n = c.name;
    format(c.f32, c.part, c.sectors, c.spc);
    std::vector<std::string> want;
    FatLog f;
    bool made = true;
    for (int k = 0; k < 20; k++) {            // 20 file: FAT32 loại 1 sector/cluster chỉ có 16 mục mỗi cluster thư mục
      const char *e = f.create(io);
      if (c.f32 && c.spc == 1 && k == 16) { check(e && !strncmp(e, "thu muc goc day", 15), n + ": het cho trong thu muc goc thi bao loi"); break; }
      made = made && !e && f.number() == k + 1;
      want.push_back(text(k * 137, k));
      feed(f, want.back(), 1000 + k * 111);
      made = made && f.sync() && f.size() == want.back().size();
    }
    check(made, n + ": tao va ghi nhieu file, so tang dan");
    check(same(want), n + ": doc lai dung tung byte, cluster khong chong nhau, hai ban FAT giong nhau");
    save(dir, (n + ".img").c_str());
  }
  { // File có sẵn của người dùng phải còn nguyên; mục đã xóa được dùng lại
    format(true, 8192, 540000, 8);
    Reader r;
    const size_t p = r.pos(2);
    memcpy(&disk[p], "ANH     JPG", 11); wr(p + 26, 3, 2); wr(p + 28, 5000, 4);
    for (size_t f : {r.fat, r.fat + r.fatsz * 512ul}) { wr(f + 12, 4, 4); wr(f + 16, 0x0FFFFFFF, 4); }
    for (int i = 0; i < 5000; i++) disk[r.pos(3) + i] = i * 7;
    memcpy(&disk[p + 32], "\xE5" "UU     TXT", 11);
    memcpy(&disk[p + 64], "NHIP0041CSV", 11);
    const Bytes photo(disk.begin() + r.pos(3), disk.begin() + r.pos(3) + 8192);
    FatLog f;
    const char *e = f.create(io);
    const std::string s = text(3000, 5);
    feed(f, s, 700);
    f.sync();
    auto l = r.list();
    std::string back;
    std::vector<uint32_t> used;
    check(!e && f.number() == 42 && l.size() == 3 && l[1].name == "NHIP0042CSV", "dat so tiep theo file cu, dung lai muc da xoa");
    check(r.read(l[1], back, used) && back == s && std::equal(photo.begin(), photo.end(), disk.begin() + r.pos(3)) && r.next(3) == 4, "file co san con nguyen");
    save(dir, "co_san.img");
  }
  { // Mất điện ở mọi thời điểm: dữ liệu của lần sync trước phải còn, hệ FAT vẫn đọc được
    const std::string a = text(400, 1), s = text(200, 2);
    int wrong = 0, cut = 0;
    for (bool f32 : {false, true})
      for (long k = 0;; k++) {
        format(f32, 2048, f32 ? 80000 : 60000, f32 ? 1 : 4);
        FatLog f;
        f.create(io);
        feed(f, a, 900);
        f.sync();
        budget = k;
        size_t safe = a.size(), done = safe;
        for (char c : s) { f.put(c); if (++done % 900 == 0 && f.sync()) safe = done; }
        const bool whole = f.sync();
        budget = -1;
        Reader r;
        auto l = r.list();
        std::string back;
        std::vector<uint32_t> used;
        const std::string all = a + s;
        if (l.size() != 1 || !r.read(l[0], back, used) || back.size() < safe || back != all.substr(0, back.size())) wrong++;
        if (!whole && f.ok()) wrong++;
        cut++;
        FatLog g;
        if (g.create(io) || g.number() != 2) wrong++;
        if (whole) break;
      }
    check(wrong == 0 && cut > 50, "mat dien tai " + std::to_string(cut) + " thoi diem (moi lan ghi the): " + std::to_string(wrong) + " lan mat du lieu da sync");
  }
  { // Thẻ đầy: báo lỗi, phần đã ghi còn nguyên
    format(false, 0, 17000, 4);
    FatLog f;
    f.create(io);
    size_t n = 0;
    while (f.ok() && n < disk.size()) { f.put('a' + n % 26); if (++n % 4096 == 0) f.sync(); }
    Reader r;
    std::string back;
    std::vector<uint32_t> used;
    auto l = r.list();
    bool good = r.read(l[0], back, used) && back.size() > r.n * 2048ul - 8192;
    for (size_t i = 0; i < back.size(); i++) good = good && back[i] == (char)('a' + i % 26);
    check(!f.ok() && good, "the day: dung ghi, file cu doc duoc");
  }
  auto reject = [](const char *n) { FatLog f; const Bytes old = disk; const char *e = f.create(io); check(e && !f.ok() && disk == old, std::string(n) + ": tu choi, khong ghi gi (" + (e ? e : "") + ")"); };
  disk.assign(512 * 100, 0); reject("the trang");
  format(true, 2048, 80000, 1); memcpy(&disk[2048 * 512 + 3], "EXFAT   ", 8); reject("exFAT");
  format(false, 0, 4000, 4); reject("FAT12");
  format(false, 0, 60000, 4); disk.resize(512); reject("the hong");
  printf("%d loi\n", bad);
  return bad != 0;
}
