#pragma once
// Đủ để biên dịch src/imu/sdcard.cpp trên máy tính (tools/test_sdcard.cpp). Không dùng khi build cho mạch.
#include <stdint.h>
enum { PA4, PA5, PA6, PA7 };
enum { LOW, HIGH, OUTPUT, MSBFIRST, SPI_MODE0 };
struct Uart {};
uint32_t millis();
void digitalWrite(uint32_t pin, uint32_t level);
void pinMode(uint32_t pin, uint32_t mode);
