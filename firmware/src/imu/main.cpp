// IMU_Breath: đo nhịp thở + kiểm tra từng khối. Lệnh qua UART1 115200, gõ "help" để xem.
#include "breath.h"
#include "bringup.h"
#include "fat_log.h"
#include "motor_report.h"
#include "params.h"
#include "sdcard.h"

static TwoWire busImu(PIN_I2C1_SDA, PIN_I2C1_SCL);
static TwoWire busSys(PIN_I2C2_SDA, PIN_I2C2_SCL);

static const float R_SHUNT = 0.22f;            // R21
static float vbatDiv = 2.0f;                   // (R8 470k + R9 470k) / R9

static Uart bt(PIN_USART2_RX, PIN_USART2_TX);  // HC-05
static float btBaud = 9600;
static bool imuReady, screenReady;             // lệnh test làm thay đổi cấu hình thì đặt lại false để vòng đo tự mở lại
static uint32_t imuRetry, screenRetry;
static const uint8_t MPU = 0x68;               // AD0 nối GND

static bool mpuWrite(uint8_t reg, uint8_t val)
{
  busImu.beginTransmission(MPU);
  busImu.write(reg);
  busImu.write(val);
  return busImu.endTransmission() == 0;
}

static void testMpu(const char *)
{
  imuReady = false;
  imuRetry = 0;
  if (!i2cStart(busImu, PIN_I2C1_SDA, PIN_I2C1_SCL, "i2c1")) return;
  uint8_t who, d[14];
  if (!regRead(busImu, MPU, 0x75, &who, 1)) {
    report(false, "imu", "khong tra loi o 0x68");
    i2cScan(busImu, "i2c1");
    return;
  }
  mpuWrite(0x6B, 0x80);                        // reset chip: thang về +-2 g, +-250 độ/s, tắt FIFO
  delay(100);
  mpuWrite(0x6B, 0x00);
  delay(100);
  bool ok = regRead(busImu, MPU, 0x3B, d, 14);
  auto s16 = [&](int i) { return (int16_t)(d[i] << 8 | d[i + 1]); };
  float ax = s16(0) / 16384.0f, ay = s16(2) / 16384.0f, az = s16(4) / 16384.0f;
  float g = sqrtf(ax * ax + ay * ay + az * az);
  if (ok) report(g > 0.8f && g < 1.2f, "imu", "ax=", ax, " ay=", ay, " az=", az, " |a|=", g, " g (de yen phai ~1)");
  else report(false, "imu", "doc du lieu hong");
  // 0x68 = MPU6050 thật; 0x70/0x72/0x98 là chip khác đóng trên module GY-521, vẫn dùng được
  resultTag(who == 0x68 || who == 0x70 || who == 0x72 || who == 0x98, "imu id");
  Dbg.print("0x");
  Dbg.println(who, HEX);

  // Chân INT: bật data-ready kiểu chốt -> phải lên cao; tắt và xóa cờ -> phải xuống thấp
  uint8_t st;
  pinMode(PIN_IMU_INT, INPUT);
  mpuWrite(0x37, 0x20);
  mpuWrite(0x38, 0x01);
  delay(20);
  bool hi = digitalRead(PIN_IMU_INT);
  mpuWrite(0x38, 0x00);
  regRead(busImu, MPU, 0x3A, &st, 1);
  delay(5);
  bool lo = !digitalRead(PIN_IMU_INT);
  report(hi && lo, "imu int", hi ? (lo ? "dao muc dung" : "ket muc cao") : "khong len muc cao");
}

static void testSys(const char *)
{
  screenReady = false;                         // màn hình đo tự mở lại bus và vẽ lại sau 5 giây
  if (!i2cStart(busSys, PIN_I2C2_SDA, PIN_I2C2_SCL, "i2c2")) return;
  float v = 0, a = 0;
  bool ina = readIna219(busSys, R_SHUNT, v, a);
  if (ina) report(v > 3.0f && v < 4.3f && a > 0, "ina219", "VBAT=", v, " V  I=", a * 1000, " mA (pin 3.0-4.2 V)");
  else report(false, "ina219", "khong tra loi o 0x40");

  float vb = readPinVolt(PIN_VBAT_ADC) * vbatDiv;
  if (ina) report(fabsf(vb - v) < 0.06f * v, "vbat adc", vb, " V, lech INA219 ", (vb - v) * 1000, " mV");
  else report(vb > 3.0f && vb < 4.3f, "vbat adc", vb, " V");
  testOled(busSys);
  screenRetry = millis() | 1;
}

// ---------- Ghi thẻ SD: 6 trục + nhịp thở, 50 dòng/giây ----------
static FatLog card;
static float sdOn = 1;                         // thông số "sdlog"
static uint32_t cardRetry, cardRow, cardT0;
static const char *cardErr = "";

static void cardStop()                         // chốt file đang ghi; lần ghi sau mở file mới
{
  card.sync();
  card = FatLog();
  cardRetry = 0;
}

static bool cardStart()
{
  cardRetry = millis() | 1;
  cardErr = sdOpen();
  if (!cardErr) cardErr = card.create(sdIo);
  if (cardErr) return false;
  for (const char *p = "ms,ax,ay,az,gx,gy,gz,bpm\r\n"; *p;) card.put(*p++);
  cardRow = 0;
  cardT0 = millis();
  return card.sync();
}

static void pollCard()
{
  static uint32_t last;
  if (!sdOn) {
    if (card.ok()) cardStop();
    return;
  }
  if (!card.ok()) {
    if (!cardRetry || millis() - cardRetry > 10000) cardStart();   // chưa cắm thẻ: thử lại mỗi 10 giây
  } else if (millis() - last >= 5000) {        // mất điện đột ngột chỉ mất tối đa 5 giây cuối
    last = millis();
    card.sync();
  }
}

static void testSd(const char *)
{
  cardStop();
  const bool ok = cardStart();
  if (ok) report(true, "sd", sdMegabytes(), " MB, ghi duoc file NHIP so ", card.number());
  else report(false, "sd", cardErr ? cardErr : "ghi the loi");
}

static void testBt(const char *)
{
  // Đường TXD của HC-05 nghỉ ở mức cao; kéo xuống yếu mà vẫn cao là module có nguồn
  bt.end();
  pinMode(PIN_USART2_RX, INPUT_PULLDOWN);
  delay(2);
  bool ok = digitalRead(PIN_USART2_RX);
  pinMode(PIN_BLE_STATE, INPUT);
  report(ok, "hc05", ok ? "TXD muc cao, " : "TXD muc thap (module chua co nguon?), ",
         digitalRead(PIN_BLE_STATE) ? "dang ket noi" : "chua ket noi");
  bt.begin(btBaud);
}

static void bridgeBt(const char *)
{
  Dbg.println("60 giay: go chu hai chieu UART <-> dien thoai (HC-05)");
  uint32_t t0 = millis(), rx = 0;
  while (millis() - t0 < 60000) {
    while (bt.available()) { Dbg.write(bt.read()); rx++; }
    while (Dbg.available()) bt.write(Dbg.read());
  }
  Dbg.println();
  report(rx > 0, "bt chat", "nhan tu dien thoai ", rx, " byte");
}

static void testBtn(const char *)
{
  static const uint32_t pins[] = {PIN_BTN_USER};
  static const char *const names[] = {"nut USER"};
  pinMode(PIN_BTN_USER, INPUT);                // R4 kéo xuống, nhấn = mức cao
  watchButtons(pins, names, 1, HIGH);
}

static void mcoOut(const char *)
{
  pinMode(PIN_MCO, OUTPUT);
  HAL_RCC_MCOConfig(RCC_MCO, RCC_MCOSOURCE_HSE, RCC_MCODIV_1);
  Dbg.println("TP1 (PA8) dang xuat 8 MHz tu thach anh, do bang oscilloscope. Reset de tat.");
}

// ---------- Đo nhịp thở ----------
static Breath breath;
static uint32_t lost, computeMs;                     // số lần tràn FIFO; thời gian tính lâu nhất

static uint32_t csvRow;                              // trục thời gian của log theo số mẫu, đều tuyệt đối 20 ms

struct CardOut : Print {
  size_t write(uint8_t c) override { card.put(c); return 1; }
  using Print::write;
};

static void printRow(Print &out, uint32_t ms, const float a[3], const float w[3])
{
  out.print(ms);
  for (int i = 0; i < 3; i++) { out.print(','); out.print(a[i], 4); }
  for (int i = 0; i < 3; i++) { out.print(','); out.print(w[i], 2); }
  out.print(',');
  if (!isnan(breath.bpm())) out.print(breath.bpm(), 1);
  out.println();
}

// 30 kết quả gần nhất, mỗi giây một số, mỗi số tính trên 30 giây: trung bình của chúng ứng với 60 giây vừa qua
static float recent[30];
static uint8_t recentAt;

static void lostSamples()                            // trục thời gian trên thẻ nhảy theo đồng hồ, không dồn lại
{
  breath.reset();
  for (float &x : recent) x = NAN;
  cardRow = max(cardRow, (millis() - cardT0) / 20);
}

// 50 Hz vào FIFO của chip: vòng lặp chính bận tới ~0,8 s (tính toán, vẽ OLED) vẫn không mất mẫu
static bool imuStart()
{
  uint8_t who;
  if (!i2cStart(busImu, PIN_I2C1_SDA, PIN_I2C1_SCL, nullptr)) return false;
  busImu.setClock(400000);
  if (!regRead(busImu, MPU, 0x75, &who, 1)) return false;
  mpuWrite(0x6B, 0x80);
  delay(100);
  mpuWrite(0x6B, 0x01);                              // xung nhịp theo gyro
  delay(50);
  mpuWrite(0x1A, 0x04);                              // lọc thông thấp ~20 Hz
  if (who != 0x68) mpuWrite(0x1D, 0x04);             // MPU6500 trở đi: lọc gia tốc nằm ở thanh ghi riêng
  mpuWrite(0x19, 19);                                // 1 kHz / 20
  mpuWrite(0x1B, 0x00);                              // +-250 độ/s
  mpuWrite(0x1C, 0x00);                              // +-2 g
  mpuWrite(0x23, 0x78);                              // FIFO: gyro XYZ + gia tốc XYZ
  mpuWrite(0x6A, 0x04);
  lostSamples();
  return mpuWrite(0x6A, 0x40);
}

static bool pollImu(bool csv)      // true = có kết quả nhịp thở mới
{
  static uint32_t lastData;
  if (!imuReady) {
    if (imuRetry && millis() - imuRetry < 3000) return false;
    imuRetry = millis() | 1;
    imuReady = imuStart();
    lastData = millis();
    return false;
  }
  uint16_t bytes;
  if (!regRead16(busImu, MPU, 0x72, bytes) || millis() - lastData > 1000) {   // mất kết nối hoặc FIFO đứng
    imuReady = false;
    imuRetry = millis() | 1;
    return false;
  }
  if (bytes >= 500) {                                // FIFO 512 byte trên MPU6500, 1024 trên MPU6050: coi như tràn
    mpuWrite(0x6A, 0x04);
    mpuWrite(0x6A, 0x40);
    lastData = millis();
    lostSamples();
    lost++;
    return false;
  }
  bool fresh = false;
  for (; bytes >= 12; bytes -= 12) {
    uint8_t d[12];
    if (!regRead(busImu, MPU, 0x74, d, 12)) {        // đọc dở thì các trục trong FIFO lệch chỗ nhau: phải mở lại từ đầu
      imuReady = false;
      imuRetry = millis() | 1;
      return fresh;
    }
    lastData = millis();
    float a[3], w[3];
    for (int i = 0; i < 3; i++) {
      a[i] = (int16_t)(d[2 * i] << 8 | d[2 * i + 1]) / 16384.0f;
      w[i] = (int16_t)(d[2 * i + 6] << 8 | d[2 * i + 7]) / 131.0f;
    }
    const uint32_t t = millis();
    if (breath.add(a, w)) {
      fresh = true;
      recent[recentAt++ % 30] = breath.bpm();
      computeMs = max(computeMs, millis() - t);
    }
    if (csv) printRow(Dbg, csvRow++ * 20, a, w);
    if (card.ok()) {
      static CardOut out;
      printRow(out, cardRow++ * 20, a, w);
    }
  }
  return fresh;
}

static const char *stateName()
{
  static const char *const S[] = {"CHO 15-20 GIAY", "DANG DO", "DANG CU DONG", "TIN HIEU YEU"};
  return imuReady ? S[breath.state()] : "MAT IMU";
}

static void cmdStat(const char *)
{
  report(imuReady, "stat", stateName(), "  nhip=", breath.bpm(), "/phut q=", breath.quality(), " cu dong=", breath.motion(),
         " g  tran FIFO=", lost, "  tinh ", computeMs, " ms");
}

// Ghi dữ liệu thô để chỉnh thuật toán trên máy tính: .\nap imu --cmd "log 120" --csv tho1
static void cmdLog(const char *arg)
{
  const uint32_t ms = constrain(parseNum(arg), 1, 3600) * 1000, t0 = millis();
  flushInput();
  Dbg.println("ms,ax,ay,az,gx,gy,gz,bpm");
  pollImu(false);                                    // bỏ mẫu cũ đang nằm trong FIFO
  csvRow = 0;
  while (millis() - t0 < ms && !Dbg.available()) {
    pollImu(true);
    pollCard();
    delay(20);
  }
}

// Đếm nhịp thở bằng mắt đúng 60 giây rồi gõ số đếm được -> MAE, Bland–Altman
static void cmdCompare(const char *)
{
  flushInput();
  Dbg.println("Dem nhip tho trong dung 60 giay, het gio go ngay so dem duoc roi Enter. Lam lai bao nhieu lan cung duoc, go x de ket thuc.");
  Dbg.println("ms,mach,maydo");
  Agreement g;
  float ref;
  while (askNumber(ref, [] { pollImu(false); pollCard(); return true; })) {
    float sum = 0;
    int n = 0;
    for (float x : recent) if (!isnan(x)) { sum += x; n++; }
    if (n < 20) {
      Dbg.println("60 giay vua roi mach khong do duoc lien tuc (cu dong, tin hieu yeu), bo qua lan nay");
      continue;
    }
    g.add(sum / n, ref);
    Dbg.print(millis()); Dbg.print(','); Dbg.print(sum / n, 2); Dbg.print(','); Dbg.println(ref, 2);
  }
  report(g.n > 0, "compare", g.n, " cap, MAE=", g.mae(), ", lech TB=", g.bias(), ", gioi han 95%=", g.bias() - g.limit(), " .. ", g.bias() + g.limit());
}

static void cmdPower(const char *arg)
{
  cardStop();
  if (imuReady) mpuWrite(0x6B, 0x40);                // IMU ngủ, sau lệnh này tự khởi động lại
  imuReady = false;
  imuRetry = 0;
  screenReady = false;
  if (!i2cStart(busSys, PIN_I2C2_SDA, PIN_I2C2_SCL, "i2c2")) return;
  Dbg.println("IMU ngu; HC-05 va the SD van co nguon (rut ra neu muon do rieng phan con lai)");
  powerCommand(arg, busSys, R_SHUNT);
  screenRetry = millis() | 1;
}

static void drawScreen()
{
  char s[24];
  if (isnan(breath.bpm())) oledLine(busSys, 0, "-- /PHUT", true);
  else {
    const int x = lroundf(breath.bpm() * 10);
    snprintf(s, sizeof s, "%d.%d", x / 10, x % 10);
    oledLine(busSys, 0, s, true);
  }
  oledLine(busSys, 3, "NHIP THO / PHUT", false);
  oledLine(busSys, 5, stateName(), false);
  if (card.ok()) snprintf(s, sizeof s, "DANG GHI NHIP%04d", card.number());
  else snprintf(s, sizeof s, sdOn ? "KHONG GHI DUOC THE" : "");
  oledLine(busSys, 6, s, false);
  const int cv = lroundf(readPinVolt(PIN_VBAT_ADC) * vbatDiv * 100);   // đơn vị 0,01 V
  snprintf(s, sizeof s, "PIN %d.%02d V%s", cv / 100, cv % 100, cv < 340 ? "  SAP HET" : "");
  oledLine(busSys, 7, s, false);
}

static void pollScreen(bool redraw)
{
  static uint32_t last;
  if (!screenReady) {
    if (screenRetry && millis() - screenRetry < 5000) return;
    screenRetry = millis() | 1;
    if (!i2cStart(busSys, PIN_I2C2_SDA, PIN_I2C2_SCL, nullptr)) return;
    busSys.setClock(400000);
    screenReady = oledInit(busSys);
    redraw = true;
  }
  if (!screenReady || (!redraw && millis() - last < 1500)) return;
  last = millis();
  screenReady = i2cPing(busSys, 0x3C);
  if (screenReady) drawScreen();
}

const Param PARAMS[] = {
  {"qmin", &breath.qMin, 0.1f, 0.95f, "do ro chu ky toi thieu; hay bao TIN HIEU YEU thi giam"},
  {"move", &breath.moveG, 0.005f, 1, "g, nguong cu dong; hay bao DANG CU DONG thi tang"},
  {"gyro", &breath.gyroG, 0, 1, "trong so gyro, g tren moi do/s"},
  {"bpmmin", &breath.bpmMin, 5, 20, "nhip/phut"},
  {"bpmmax", &breath.bpmMax, 20, 60, "nhip/phut"},
  {"vbat", &vbatDiv, 1, 4, "he so chia ap pin; chinh theo dong ho do"},
  {"sdlog", &sdOn, 0, 1, "1 = tu ghi the SD khi co the"},
  {"btbaud", &btBaud, 1200, 115200, "toc do HC-05 (save roi reset)"},
};
const int PARAM_COUNT = sizeof(PARAMS) / sizeof(PARAMS[0]);

const Cmd CMDS[] = {
  {"chip", "ID chip, thach anh", true, testChip},
  {"vdda", "do 3V3 qua VREFINT", true, testVdda},
  {"imu", "MPU6050: ID, gia toc, chan INT", true, testMpu},
  {"sys", "INA219, do pin, OLED", true, testSys},
  {"sd", "the microSD: mo the, tao file moi, ghi thu", true, testSd},
  {"bt", "HC-05 co nguon khong", true, testBt},
  {"btn", "nut USER (bam tay)", false, testBtn},
  {"chat", "chat voi dien thoai qua HC-05", false, bridgeBt},
  {"stat", "nhip tho dang do", false, cmdStat},
  {"log", "log <giay>: in CSV 6 truc, 50 dong/giay", false, cmdLog},
  {"compare", "so voi nhip tho dem bang mat trong 60 giay", false, cmdCompare},
  {"power", "dong pin theo che do run/slow/sleep/stop/standby", false, cmdPower},
  {"mco", "xuat 8 MHz ra TP1", false, mcoOut},
};
const int CMD_COUNT = sizeof(CMDS) / sizeof(CMDS[0]);

void setup()
{
  pinMode(PIN_BTN_USER, INPUT);
  boardBegin();
  paramsBegin();
  bt.begin(btBaud);
}

void loop()
{
  static uint32_t lastBtn;
  static uint8_t hist = 0xFF;
  boardHeartbeat();
  consolePoll();
  const bool fresh = pollImu(false);
  if (fresh) {                                       // mỗi giây một dòng sang điện thoại
    bt.print("nhip=");
    isnan(breath.bpm()) ? bt.print("--") : bt.print(breath.bpm(), 1);
    bt.print(" ");
    bt.println(stateName());
  }
  if (millis() - lastBtn >= 10) {
    lastBtn = millis();
    if (pressed(PIN_BTN_USER, HIGH, hist)) {   // nút USER: đo lại từ đầu, sang file mới
      breath.reset();
      cardStop();
    }
  }
  pollCard();
  pollScreen(fresh);
}
