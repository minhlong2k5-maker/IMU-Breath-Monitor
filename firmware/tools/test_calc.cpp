// Test công thức trên máy tính:  g++ -Iinclude tools/test_calc.cpp -o logs/test_calc.exe && logs/test_calc.exe
#include <stdio.h>
#include "calc.h"

static int bad = 0;
static void near(const char *name, float got, float want, float tol)
{
  bool ok = fabsf(got - want) <= tol;
  if (!ok) bad++;
  printf("%s %s: %.4f (can %.4f)\n", ok ? "ok " : "SAI", name, got, want);
}

int main()
{
  near("VM P16: 1,0909 V -> 12 V", dividerIn(1.0909f, 100e3, 10e3), 12.0f, 0.01f);
  near("VBAT IMU: 2,1 V -> 4,2 V", dividerIn(2.1f, 470e3, 470e3), 4.2f, 0.001f);
  near("VDDA: raw 1489 -> 3,3 V", vddaFromVref(1489), 3.3f, 0.01f);
  near("INA219 bus: 5 V = 1250 LSB", ina219Bus(1250 << 3), 5.0f, 0.001f);
  near("INA219 bus bo qua co trang thai", ina219Bus((1250 << 3) | 0x3), 5.0f, 0.001f);
  near("INA219 22 mV / 0,22 ohm = 100 mA", ina219Amp(2200, 0.22f), 0.1f, 1e-4f);
  near("INA219 am", ina219Amp(0xFFFF, 0.1f), -0.0001f, 1e-6f);
  near("ADS1115 2,5 V", ads1115Volt(13333), 2.5f, 0.001f);
  near("ADS1115 am", ads1115Volt(0xFFFF), -187.5e-6f, 1e-7f);
  near("INA240 +0,5 V = 1 A", ina240Amp(2.15f, 1.65f), 1.0f, 1e-3f);
  near("INA240 -0,75 V = -1,5 A", ina240Amp(0.9f, 1.65f), -1.5f, 1e-3f);
  near("NTC 10k = 25 do", ntcCelsius(2048), 25.0f, 0.1f);
  near("NTC 3,588k ~ 50 do (B3950)", ntcCelsius(1081), 50.0f, 0.5f);
  if (!isnan(ntcCelsius(4095)) || !isnan(ntcCelsius(0))) { bad++; puts("SAI NTC ho/chap phai la nan"); }
  // Ví dụ CRC 1-Wire trong Maxim AN27: ROM 02 1C B8 01 00 00 00, CRC A2
  const uint8_t rom[] = {0x02, 0x1C, 0xB8, 0x01, 0x00, 0x00, 0x00, 0xA2};
  near("CRC8 AN27", crc8(rom, 7), 0xA2, 0);
  near("CRC8 ca goi = 0", crc8(rom, 8), 0, 0);
  printf("%d loi\n", bad);
  return bad;
}
