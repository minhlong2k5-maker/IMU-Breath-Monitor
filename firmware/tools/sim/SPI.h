#pragma once
#include <stdint.h>
struct SPISettings { SPISettings(uint32_t hz, int, int) : hz(hz) {} uint32_t hz; };
struct SPIClass {
  SPIClass(uint32_t, uint32_t, uint32_t) {}
  void begin() {}
  void beginTransaction(SPISettings s);
  void endTransaction() {}
  uint8_t transfer(uint8_t out);
};
