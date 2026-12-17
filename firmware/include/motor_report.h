#pragma once
// Số liệu cho báo cáo: đáp ứng bước và so sánh hai phép đo. C++ thuần, test bằng tools/test_motor.cpp.
#include <math.h>

// Nạp tốc độ mỗi 5 ms từ lúc ra lệnh. Lấy trung bình 8 mẫu để nấc phân giải của encoder không bị tính là vọt lố.
struct StepMeter {
  float target, peak = 0, settle = 0, buf[8] = {}, sum = 0;
  int n = 0;
  explicit StepMeter(float t) : target(t) {}
  void add(float rpm)
  {
    sum += rpm - buf[n & 7];
    buf[n & 7] = rpm;
    n++;
    const float r = sum / 8 / target;
    if (r > peak) peak = r;
    if (fabsf(r - 1) > 0.05f) settle = n * 0.005f;
  }
  float overshoot() const { return peak > 1 ? (peak - 1) * 100 : 0; }   // %
};

// MAE và Bland–Altman giữa mạch (a) và máy đo chuẩn (b)
struct Agreement {
  int n = 0;
  float sum = 0, sq = 0, abs = 0;
  void add(float a, float b) { const float d = a - b; n++; sum += d; sq += d * d; abs += fabsf(d); }
  float mae() const { return n ? abs / n : NAN; }
  float bias() const { return n ? sum / n : NAN; }
  float limit() const { return n > 1 ? 1.96f * sqrtf(fmaxf(0, (sq - sum * sum / n) / (n - 1))) : NAN; }   // giới hạn = bias ± limit
};
