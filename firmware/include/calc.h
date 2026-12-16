#pragma once
// Công thức thuần C++, không đụng phần cứng -> test trên máy tính bằng tools/test_calc.cpp
#include <math.h>
#include <stdint.h>

// Bộ chia áp: áp tại chân ADC -> áp phía trên
inline float dividerIn(float vAdc, float rTop, float rBottom) { return vAdc * (rTop + rBottom) / rBottom; }

// VREFINT của STM32F103 điển hình 1,20 V (1,16-1,24 V theo DS5319) -> suy ra VDDA, sai số khoảng 3 %
inline float vddaFromVref(uint16_t raw) { return raw ? 1.20f * 4095.0f / raw : 0; }

// INA219: thanh ghi bus 0x02, LSB 4 mV ở bit 3; thanh ghi shunt 0x01, LSB 10 uV có dấu
inline float ina219Bus(uint16_t reg) { return (reg >> 3) * 0.004f; }
inline float ina219Amp(uint16_t reg, float rShunt) { return (int16_t)reg * 10e-6f / rShunt; }

// ADS1115 ở thang +-6,144 V: 187,5 uV/LSB
inline float ads1115Volt(uint16_t reg) { return (int16_t)reg * 187.5e-6f; }

// Đọc số thập phân đơn giản "-12.5"; atof của thư viện kéo theo ~8 KB Flash
inline float parseNum(const char *s)
{
  while (*s == ' ') s++;
  const bool neg = *s == '-';
  if (neg) s++;
  float v = 0, scale = 1;
  for (bool frac = false; (*s >= '0' && *s <= '9') || (*s == '.' && !frac); s++) {
    if (*s == '.') { frac = true; continue; }
    v = v * 10 + (*s - '0');
    if (frac) scale *= 10;
  }
  return (neg ? -v : v) / scale;
}

// INA240A1 20 V/V, shunt 25 mOhm, điểm 0 ở giữa nguồn -> 0,5 V/A
inline float ina240Amp(float v, float vZero) { return (v - vZero) / (20.0f * 0.025f); }

// NTC 10k B3950 nối xuống GND, điện trở 10k kéo lên 3V3
inline float ntcCelsius(uint16_t raw)
{
  if (raw == 0 || raw >= 4095) return NAN;
  float r = 10000.0f * raw / (4095.0f - raw);
  return 1.0f / (1.0f / 298.15f + logf(r / 10000.0f) / 3950.0f) - 273.15f;
}

// CRC8 của DS18B20; tính cả byte CRC ở cuối thì kết quả phải bằng 0
inline uint8_t crc8(const uint8_t *p, int n)
{
  uint8_t crc = 0;
  while (n--) {
    uint8_t b = *p++;
    for (int i = 0; i < 8; i++, b >>= 1) crc = (crc >> 1) ^ (((crc ^ b) & 1) ? 0x8C : 0);
  }
  return crc;
}
