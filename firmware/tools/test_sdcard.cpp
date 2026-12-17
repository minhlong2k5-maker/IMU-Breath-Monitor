// Chạy đúng src/imu/sdcard.cpp + fat_log.h với một thẻ SD giả lập ở mức từng byte SPI (theo SD Physical Layer, chế độ SPI).
#include <deque>
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>
#include "../src/imu/sdcard.cpp"
#include "fat_log.h"
static int bad = 0;
static void check(bool ok, const std::string &n) { if (!ok) bad++; printf("%s %s\n", ok ? "ok " : "SAI", n.c_str()); }

struct Card {
  bool present = true, v2 = true, hc = true, locked = false, stuckInit = false, dieOnWrite = false;
  std::vector<uint8_t> mem = std::vector<uint8_t>(40000 * 512);
  bool cs = true, ready = false, idle = false, app = false;
  int wake = 0, acmd = 0, skip = 0, wrongSpeed = 0, protocol = 0;
  uint32_t hz = 0;
  std::vector<uint8_t> in, data;
  std::deque<uint8_t> out;
  long writeAt = -1;
  bool status = false;                        // lỗi ghi báo ở CMD13

  static uint8_t crc7(const uint8_t *p) { uint8_t c = 0; for (int i = 0; i < 5; i++) for (int b = 7; b >= 0; b--) { const int f = ((c >> 6) ^ (p[i] >> b)) & 1; c = (c << 1 & 0x7F) ^ (f ? 9 : 0); } return c << 1 | 1; }
  void say(std::initializer_list<int> v) { for (int x : v) out.push_back(x); }
  void block(const uint8_t *p, int n) { for (int i = 0; i < 20; i++) out.push_back(0xFF); out.push_back(0xFE); for (int i = 0; i < n; i++) out.push_back(p[i]); say({0x12, 0x34}); }
  void run()
  {
    const int cmd = in[0] & 0x3F;
    const uint32_t arg = in[1] << 24 | in[2] << 16 | in[3] << 8 | in[4];
    const bool wasApp = app;
    app = false;
    if ((cmd == 0 || cmd == 8) && in[5] != crc7(in.data())) protocol++;
    if (cmd == 0) { if (wake < 74) return; idle = true; ready = false; acmd = 0; out.push_back(0xFF); out.push_back(0x01); return; }
    if (!idle) return;
    out.push_back(0xFF);                      // Ncr
    const int r1 = ready ? 0 : 1;
    if (cmd == 8) { if (!v2) say({5}); else say({r1, 0, 0, (int)(arg >> 8 & 15), (int)(arg & 255)}); return; }
    if (cmd == 55) { app = true; say({r1}); return; }
    if (cmd == 41 && wasApp) { if (++acmd > 8 && !stuckInit && (!hc || arg & 0x40000000)) ready = true; say({ready ? 0 : 1}); return; }
    if (!ready) { say({5}); return; }
    if (hz > 25000000) wrongSpeed++;
    if (cmd == 58) { say({0, hc ? 0xC0 : 0x80, 0xFF, 0x80, 0}); return; }
    if (cmd == 16) { say({arg == 512 ? 0 : 0x40}); return; }
    if (cmd == 13) { say({0, status ? 0x20 : 0}); status = false; return; }
    if (cmd == 9) {
      uint8_t c[16] = {};
      if (hc) { c[0] = 0x40; c[7] = 0; c[8] = 0x3B; c[9] = 0x37; }                  // (0x3B37+1) x 512 KB = 7580 MB
      else { c[5] = 9; c[6] = 3; c[7] = 0xB4; c[8] = 0xC0; c[9] = 3; c[10] = 0x80; }  // (3795+1) x 512 x 512 = 949 MB
      say({0}); block(c, 16); return;
    }
    if (cmd == 17 || cmd == 24) {
      const uint64_t at = hc ? arg * 512ull : arg;
      if (at % 512) { say({0x20}); return; }
      if (at + 512 > mem.size()) { say({0x40}); return; }
      say({0});
      if (cmd == 17) block(&mem[at], 512);
      else { writeAt = at; skip = 1; data.clear(); }
      return;
    }
    say({r1 | 4});
  }
  uint8_t clock(uint8_t b)
  {
    if (!present) return 0xFF;
    if (cs) { if (b == 0xFF) wake += 8; return 0xFF; }
    uint8_t r = 0xFF;
    if (!out.empty()) { r = out.front(); out.pop_front(); return r; }
    if (writeAt >= 0) {
      if (skip) { skip--; return 0xFF; }
      if (data.empty() && b != 0xFE) return 0xFF;
      data.push_back(b);
      if (data.size() == 515) {
        if (locked) status = true; else memcpy(&mem[writeAt], &data[1], 512);
        writeAt = -1;
        if (dieOnWrite) { present = false; return 0xFF; }
        out.push_back(0xE5);
        for (int i = 0; i < 300; i++) out.push_back(0x00);   // bận
      }
      return r;
    }
    if (in.empty() && (b & 0xC0) != 0x40) return r;
    in.push_back(b);
    if (in.size() == 6) { run(); in.clear(); }
    return r;
  }
};
static Card sd;
static uint64_t bytes;
uint32_t millis() { return bytes / 1000; }                    // ~1 us mỗi byte
void pinMode(uint32_t, uint32_t) {}
void digitalWrite(uint32_t pin, uint32_t level) { if (pin == PA4) { sd.cs = level; if (level) { sd.in.clear(); sd.out.clear(); } } }
void SPIClass::beginTransaction(SPISettings s) { sd.hz = s.hz; if (s.hz > 400000 && !sd.ready) sd.wrongSpeed++; }
uint8_t SPIClass::transfer(uint8_t b) { bytes++; return sd.clock(b); }

static void format16(std::vector<uint8_t> &m)
{
  auto w = [&](size_t at, uint32_t v, int n) { while (n--) { m[at++] = v; v >>= 8; } };
  memcpy(&m[0], "\xEB\x3C\x90MSDOS5.0", 11);
  w(11, 512, 2); w(13, 4, 1); w(14, 1, 2); w(16, 2, 1); w(17, 512, 2); w(19, 40000, 2); w(21, 0xF8, 1); w(22, 40, 2); w(510, 0xAA55, 2);
  w(512, 0xFFFFFFF8, 4); w(41 * 512, 0xFFFFFFF8, 4);
}

int main()
{
  const uint8_t cmd0[] = {0x40, 0, 0, 0, 0}, cmd8[] = {0x48, 0, 0, 1, 0xAA};
  check(Card::crc7(cmd0) == 0x95 && Card::crc7(cmd8) == 0x87, "CRC7 cua the gia lap dung vi du trong dac ta");
  const struct { const char *name; bool v2, hc; uint32_t mb; } KIND[] = {{"SDHC", true, true, 7580}, {"SDSC v2", true, false, 949}, {"SDSC v1", false, false, 949}};
  for (auto &k : KIND) {
    const std::string n = k.name;
    sd = Card();
    sd.v2 = k.v2; sd.hc = k.hc;
    format16(sd.mem);
    const char *e = sdOpen();
    check(!e, n + ": mo the " + (e ? e : ""));
    check(sdMegabytes() == k.mb, n + ": dung luong " + std::to_string(sdMegabytes()) + " MB");
    uint8_t a[512], b[512];
    for (int i = 0; i < 512; i++) a[i] = i * 31 + 7;
    check(sdIo(39999, a, true) && sdIo(39999, b, false) && !memcmp(a, b, 512) && !memcmp(&sd.mem[39999 * 512], a, 512), n + ": ghi, doc lai dung sector");
    check(!sdIo(40000, b, false) && !sdIo(40000, b, true) && sdIo(39999, b, false), n + ": ngoai the thi bao loi, sau do van dung tiep duoc");
    FatLog f;
    e = f.create(sdIo);
    for (int i = 0; i < 5000; i++) f.put('A' + i % 26);
    check(!e && f.sync() && !memcmp(&sd.mem[81 * 512], "NHIP0001CSV", 11) && !memcmp(&sd.mem[113 * 512], "ABCDEFGH", 8), n + ": tao file log " + (e ? e : ""));
    check(!sd.wrongSpeed && !sd.protocol, n + ": khoi dong o 400 kHz, CRC cua CMD0 va CMD8 dung");
    sdOpen();
    check(!f.create(sdIo) && f.number() == 2, n + ": mo lai khong can rut the");
    sd.locked = true;
    check(!sdIo(5000, a, true), n + ": ghi that bai phai bao loi");
  }
  sd = Card(); sd.present = false;
  uint64_t t = millis();
  check(sdOpen() && millis() - t < 5, "khong co the: bao loi ngay");
  sd = Card(); sd.stuckInit = true; t = millis();
  check(sdOpen() && millis() - t < 600, "the khong khoi dong xong: bo cuoc sau 0,5 giay");
  sd = Card(); format16(sd.mem); sdOpen();
  uint8_t a[512] = {};
  sd.dieOnWrite = true; t = millis();
  check(!sdIo(9, a, true) && !sdIo(9, a, false) && millis() - t < 600, "rut the giua luc ghi: bao loi, khong treo");
  printf("%d loi\n", bad);
  return bad != 0;
}
