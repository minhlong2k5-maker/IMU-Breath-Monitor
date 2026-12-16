// Mô phỏng:   g++ -std=gnu++17 -O2 -Wall -Wextra -Iinclude tools/test_breath.cpp -o logs/test_breath.exe && logs/test_breath.exe
// Dữ liệu thật: logs/test_breath.exe <file.csv>   (ms,ax,ay,az,gx,gy,gz lấy từ lệnh "log" trên mạch)
#include <initializer_list>
#include <stdio.h>
#include <stdlib.h>
#include "breath.h"
static int bad = 0;
static float gauss() { float s = 0; for (int i = 0; i < 12; i++) s += rand() / (float)RAND_MAX; return s - 6; }

struct Body {                 // biên độ nhỏ là giả định: ngực nghiêng ~1 độ mỗi nhịp, nhiễu cỡ MPU6050
  float bpm = 15, tilt = 1.0f, noise = 1, heart = 0.003f, yaw = 0, pitch = 0, jitter = 0;
  double ph = 0, t = 0;
  float rate = 1, last = 0;
  void sample(float a[3], float w[3], bool walk)
  {
    const float dt = 1.0f / Breath::FS;
    t += dt;
    double before = ph;
    ph += bpm * rate / 60 * dt;
    if ((long)ph != (long)before) rate = 1 + jitter * gauss();   // mỗi nhịp dài ngắn khác nhau
    const float p = ph - floor(ph);                 // hít 40 %, thở ra 60 %
    const float s = p < 0.4f ? 0.5f - 0.5f * cosf(3.14159f * p / 0.4f) : 0.5f + 0.5f * cosf(3.14159f * (p - 0.4f) / 0.6f);
    const float ang = tilt * s, om = (ang - last) / dt;
    last = ang;
    const float th = (pitch + ang) * 0.0174533f, h = heart * powf(fmaxf(0, sinf(6.2832f * 1.2f * t)), 6);
    const float g[3] = {sinf(th), 0, cosf(th) + h}, c = cosf(yaw), z = sinf(yaw);
    a[0] = c * g[0]; a[1] = z * g[0]; a[2] = g[2];
    w[0] = -z * om; w[1] = c * om; w[2] = 0;
    if (walk) { a[2] += 0.3f * sinf(6.2832f * 1.8f * t); a[0] += 0.15f * sinf(6.2832f * 0.9f * t); w[0] += 30 * sinf(6.2832f * 0.9f * t); }
    for (int i = 0; i < 3; i++) { a[i] += noise * 0.004f * gauss(); w[i] += noise * 0.08f * gauss() + 1.5f; }   // có lệch 0 của gyro
  }
};
static void run(Body &b, Breath &br, float secs, bool walk = false, float *worst = nullptr, int *valid = nullptr, int *total = nullptr)
{
  for (int i = 0; i < secs * Breath::FS; i++) {
    float a[3], w[3];
    b.sample(a, w, walk);
    if (br.add(a, w)) {
      if (total) ++*total;
      if (br.state() == Breath::OK) { if (valid) ++*valid; if (worst) *worst = fmaxf(*worst, fabsf(br.bpm() - b.bpm)); }
    }
  }
}
static void check(bool ok, const char *n, float v) { if (!ok) bad++; printf("%s %-52s %.2f\n", ok ? "ok " : "SAI", n, v); }

static int replay(const char *path)
{
  FILE *f = fopen(path, "r");
  if (!f) { printf("khong mo duoc %s\n", path); return 1; }
  static const char *const S[] = {"khoi dong", "OK", "cu dong", "yeu"};
  static Breath br;
  char line[200];
  float ms, a[3], w[3];
  while (fgets(line, sizeof line, f))
    if (sscanf(line, "%f,%f,%f,%f,%f,%f,%f", &ms, a, a + 1, a + 2, w, w + 1, w + 2) == 7 && br.add(a, w))
      printf("%6.0f s  %5.1f nhip/phut  q=%.2f  cu dong=%.3f g  %s\n", ms / 1000, br.bpm(), br.quality(), br.motion(), S[br.state()]);
  fclose(f);
  return 0;
}

int main(int argc, char **argv)
{
  if (argc > 1) return replay(argv[1]);
  char n[96];
  for (float bpm : {6.5f, 8.0f, 12.0f, 15.0f, 20.0f, 28.0f, 36.0f})
    for (float tilt : {0.4f, 1.0f, 3.0f}) {
      float worst = 0; int valid = 0, total = 0;
      for (int k = 0; k < 8; k++) {
        Body b; Breath br;
        b.bpm = bpm; b.tilt = tilt; b.yaw = k * 0.8f; b.pitch = k * 11; b.jitter = 0.05f;
        run(b, br, 35);
        run(b, br, 60, false, &worst, &valid, &total);
      }
      snprintf(n, sizeof n, "%.1f nhip/phut, nghieng %.1f do: lech lon nhat", bpm, tilt);
      check(worst < fmaxf(1.5f, 0.1f * bpm), n, worst);
      snprintf(n, sizeof n, "  co ket qua (%% thoi gian)");
      check(valid > 0.8f * total, n, 100.0f * valid / total);
    }
  { // Không có người: phải im, không bịa số
    int valid = 0, total = 0;
    for (int k = 0; k < 20; k++) { Body b; Breath br; b.tilt = 0; b.heart = 0; run(b, br, 35); run(b, br, 60, false, nullptr, &valid, &total); }
    check(valid < 0.02f * total, "de tren ban: % thoi gian bao nham", 100.0f * valid / total);
  }
  { // Đi bộ thì báo cử động, ngồi lại thì có kết quả sau ~20 s
    Body b; Breath br;
    run(b, br, 40);
    int valid = 0, total = 0;
    run(b, br, 3, true);
    run(b, br, 20, true, nullptr, &valid, &total);
    check(valid == 0 && br.state() == Breath::MOVING, "dang di bo: khong bao nhip", valid);
    run(b, br, 25);
    check(br.state() == Breath::OK && fabsf(br.bpm() - 15) < 1.5f, "ngoi lai 25 s: co nhip", br.bpm());
  }
  { // Đổi nhịp
    Body b; Breath br;
    run(b, br, 40);
    b.bpm = 24;
    run(b, br, 40);
    check(fabsf(br.bpm() - 24) < 2, "doi 15 -> 24 sau 40 s", br.bpm());
  }
  printf("%d loi\n", bad);
  return bad != 0;
}
