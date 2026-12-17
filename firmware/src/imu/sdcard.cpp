#include "sdcard.h"
#include <SPI.h>
#include "board_config.h"

static SPIClass spi(PIN_SPI1_MOSI, PIN_SPI1_MISO, PIN_SPI1_SCK);
static bool byBlock;                                   // SDHC/SDXC tính địa chỉ theo sector, thẻ cũ tính theo byte

static bool waitFor(uint8_t want, uint32_t ms)
{
  for (const uint32_t t0 = millis(); millis() - t0 < ms;) if (spi.transfer(0xFF) == want) return true;
  return false;
}

static uint8_t command(uint8_t cmd, uint32_t arg, uint8_t crc = 0xFF)
{
  spi.transfer(0xFF);
  spi.transfer(0x40 | cmd);
  for (int s = 24; s >= 0; s -= 8) spi.transfer((uint8_t)(arg >> s));
  spi.transfer(crc);
  uint8_t r = 0xFF;
  for (int i = 0; i < 10 && (r & 0x80); i++) r = spi.transfer(0xFF);
  return r;
}

static void select(uint32_t hz)
{
  spi.beginTransaction(SPISettings(hz, MSBFIRST, SPI_MODE0));
  digitalWrite(PIN_SD_CS, LOW);
}
static void release()
{
  digitalWrite(PIN_SD_CS, HIGH);
  spi.transfer(0xFF);                                  // thẻ chỉ nhả MISO sau thêm 8 xung
  spi.endTransaction();
}
static const uint32_t FAST = 9000000;

static const char *start()
{
  uint8_t r = 0xFF, d[4] = {};
  for (int i = 0; i < 5 && r != 0x01; i++) r = command(0, 0, 0x95);
  if (r != 0x01) return "the khong tra loi CMD0: chua cam the, sai day hoac MISO ho";
  const bool v2 = command(8, 0x1AA, 0x87) == 0x01;
  if (v2) {
    for (uint8_t &b : d) b = spi.transfer(0xFF);
    if (d[3] != 0xAA) return "CMD8 doc sai";
  }
  const uint32_t t0 = millis();
  do {
    if (millis() - t0 > 500) return "the khong khoi dong xong (ACMD41)";   // dài hơn thì FIFO của IMU tràn
    command(55, 0);
    r = command(41, v2 ? 0x40000000 : 0);
  } while (r == 0x01);
  if (r != 0) return "the tu choi ACMD41";
  byBlock = false;
  if (v2) {
    if (command(58, 0) != 0) return "khong doc duoc OCR";
    for (uint8_t &b : d) b = spi.transfer(0xFF);
    byBlock = d[0] & 0x40;
  }
  return byBlock || command(16, 512) == 0 ? nullptr : "the khong nhan sector 512";
}

const char *sdOpen()
{
  digitalWrite(PIN_SD_CS, HIGH);
  pinMode(PIN_SD_CS, OUTPUT);
  spi.begin();
  spi.beginTransaction(SPISettings(400000, MSBFIRST, SPI_MODE0));
  for (int i = 0; i < 10; i++) spi.transfer(0xFF);     // >= 74 xung khi CS cao để thẻ vào chế độ SPI
  spi.endTransaction();
  select(400000);
  const char *err = start();
  release();
  return err;
}

bool sdIo(uint32_t sector, uint8_t *buf, bool write)
{
  select(FAST);
  bool ok = command(write ? 24 : 17, byBlock ? sector : sector * 512) == 0;
  if (ok && write) {
    spi.transfer(0xFF);
    spi.transfer(0xFE);
    for (int i = 0; i < 512; i++) spi.transfer(buf[i]);
    spi.transfer(0xFF);
    spi.transfer(0xFF);
    ok = (spi.transfer(0xFF) & 0x1F) == 0x05 && waitFor(0xFF, 500);
    ok = ok && command(13, 0) == 0 && spi.transfer(0xFF) == 0;   // lỗi ghi thật sự chỉ lộ ở CMD13
  } else if (ok) {
    ok = waitFor(0xFE, 300);
    for (int i = 0; ok && i < 514; i++) {
      const uint8_t b = spi.transfer(0xFF);
      if (i < 512) buf[i] = b;
    }
  }
  release();
  return ok;
}

uint32_t sdMegabytes()
{
  uint8_t c[16] = {};
  select(FAST);
  const bool ok = command(9, 0) == 0 && waitFor(0xFE, 300);
  for (int i = 0; ok && i < 18; i++) {
    const uint8_t b = spi.transfer(0xFF);
    if (i < 16) c[i] = b;
  }
  release();
  if (!ok) return 0;
  if (c[0] >> 6) return (((c[7] & 0x3Fu) << 16 | c[8] << 8 | c[9]) + 1) / 2;
  const uint32_t size = (c[6] & 3u) << 10 | c[7] << 2 | c[8] >> 6, mult = (c[9] & 3) << 1 | c[10] >> 7;
  return ((size + 1) << (mult + 2 + (c[5] & 15))) >> 20;
}
