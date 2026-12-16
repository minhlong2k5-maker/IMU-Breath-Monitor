#pragma once
// Nhịp thở từ 6 trục IMU đeo ngực. C++ thuần, test bằng tools/test_breath.cpp (mô phỏng hoặc phát lại file log thật).
// 50 Hz -> gom 10 mẫu về 5 Hz -> lọc thông dải -> tự tương quan cộng dồn 6 trục trên cửa sổ 30 s.
// Cộng dồn tự tương quan nên không cần biết IMU đeo hướng nào, trục nào mạnh thì tự góp nhiều.
#include <math.h>
#include <string.h>

class Breath {
public:
  static constexpr int FS = 50, DECIM = 10, N = 150;       // mẫu vào/s; 5 Hz; 30 s
  static constexpr float FD = (float)FS / DECIM;
  enum State : unsigned char { WARMUP, OK, MOVING, FAINT };

  // Chỉnh được qua UART
  float qMin = 0.45f;                // độ rõ chu kỳ tối thiểu, 0..1
  float moveG = 0.06f;               // g, biến động gia tốc (RMS trong 1 s) coi là đang cử động
  float gyroG = 0.01f;               // g trên mỗi độ/s: trọng số của gyro so với gia tốc
  float bpmMin = 6, bpmMax = 40;

  void reset() { *this = keep(); }

  // a: g, w: độ/s. Trả về true mỗi giây một lần, khi có kết quả mới
  bool add(const float a[3], const float w[3])
  {
    for (int i = 0; i < 3; i++) { sum_[i] += a[i]; sum_[i + 3] += w[i] * gyroG; }
    const float m = sqrtf(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]);
    mean_ += 0.05f * (m - mean_);
    e2_ += 0.02f * ((m - mean_) * (m - mean_) - e2_);
    if (++nSum_ < DECIM) return false;
    nSum_ = 0;
    if (e2_ > moveG * moveG) quiet_ = 0;
    else if (quiet_ < 1000) quiet_++;
    for (int c = 0; c < 6; c++) {
      const float x = sum_[c] / DECIM;
      sum_[c] = 0;
      if (!primed_) lp1_[c] = lp2_[c] = slow_[c] = x;
      // Thông thấp hai bậc ~0,9 Hz chặn nhịp tim, trừ đường nền ~0,05 Hz
      lp1_[c] += 0.67f * (x - lp1_[c]);
      lp2_[c] += 0.67f * (lp1_[c] - lp2_[c]);
      slow_[c] += 0.061f * (lp2_[c] - slow_[c]);
      buf_[c][pos_] = lp2_[c] - slow_[c];
    }
    primed_ = true;
    wave_ = buf_[2][pos_];
    pos_ = (pos_ + 1) % N;
    if (fill_ < N) fill_++;
    if (++tick_ < (int)FD) return false;
    tick_ = 0;
    compute();
    return true;
  }

  State state() const { return state_; }
  float bpm() const { return bpm_; }       // NAN khi chưa có kết quả tin được
  float quality() const { return q_; }
  float motion() const { return sqrtf(e2_); }
  float wave() const { return wave_; }

private:
  Breath keep() const { Breath b; b.qMin = qMin; b.moveG = moveG; b.gyroG = gyroG; b.bpmMin = bpmMin; b.bpmMax = bpmMax; return b; }

  void compute()
  {
    bpm_ = NAN;
    q_ = 0;
    // Mẫu dính cử động làm hỏng tự tương quan nên chỉ dùng đoạn yên gần nhất, ít nhất 15 s
    const int n = fill_ < quiet_ - 5 ? fill_ : quiet_ - 5;
    if (n < N / 2) { state_ = e2_ > moveG * moveG || fill_ >= N / 2 ? MOVING : WARMUP; return; }

    int lagMin = (int)(60 * FD / bpmMax), lagMax = (int)ceilf(60 * FD / bpmMin) + 1;
    if (lagMin < 2) lagMin = 2;
    if (lagMax > n * 2 / 3) lagMax = n * 2 / 3;
    if (lagMax > MAXLAG) lagMax = MAXLAG;
    float mean[6];
    for (int c = 0; c < 6; c++) {
      mean[c] = 0;
      for (int k = 0; k < n; k++) mean[c] += at(c, k);
      mean[c] /= n;
    }
    float r[MAXLAG + 1];
    for (int lag = 0; lag <= lagMax; lag = lag ? lag + 1 : lagMin - 1) {
      float xy = 0, xx = 0, yy = 0;
      for (int c = 0; c < 6; c++)
        for (int k = 0; k + lag < n; k++) {
          const float x = at(c, k) - mean[c], y = at(c, k + lag) - mean[c];
          xy += x * y;
          xx += x * x;
          yy += y * y;
        }
      r[lag] = xy / (sqrtf(xx * yy) + 1e-12f);
    }
    // Đỉnh đầu tiên cao gần bằng đỉnh cao nhất: tránh nhận nhầm 2 nhịp thành 1
    float best = 0;
    for (int l = lagMin; l < lagMax; l++)
      if (r[l] > r[l - 1] && r[l] >= r[l + 1] && r[l] > best) best = r[l];
    state_ = FAINT;
    q_ = best;
    if (best < qMin) return;
    for (int l = lagMin; l < lagMax; l++)
      if (r[l] > r[l - 1] && r[l] >= r[l + 1] && r[l] > 0.85f * best) {
        const float d = r[l - 1] - 2 * r[l] + r[l + 1];
        bpm_ = 60 * FD / (l + (d < 0 ? 0.5f * (r[l - 1] - r[l + 1]) / d : 0));
        state_ = OK;
        return;
      }
  }
  float at(int c, int ago) const { return buf_[c][(pos_ - 1 - ago + 2 * N) % N]; }

  static constexpr int MAXLAG = 100;
  float sum_[6] = {}, lp1_[6] = {}, lp2_[6] = {}, slow_[6] = {}, buf_[6][N] = {};
  float mean_ = 1, e2_ = 0, bpm_ = NAN, q_ = 0, wave_ = 0;
  int nSum_ = 0, pos_ = 0, fill_ = 0, tick_ = 0, quiet_ = 1000;
  bool primed_ = false;
  State state_ = WARMUP;
};
