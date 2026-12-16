// Chế độ năng lượng. INA219 tự lấy trung bình 68 ms trong lúc chip ngủ; chip dậy là đọc ngay kết quả đó.
#include "bringup.h"

extern "C" void SystemClock_Config(void);

static volatile bool woke;

extern "C" void RTC_Alarm_IRQHandler(void)
{
  EXTI->PR = EXTI_PR_PR17;
  RTC->CRL = (uint16_t)~RTC_CRL_ALRF & ~RTC_CRL_CNF;
  woke = true;
}

// Báo thức bằng RTC chạy LSI (~40 kHz, sai tới +-50 % theo datasheet nên thời gian ngủ chỉ gần đúng)
static bool setAlarm(float secs)
{
  __HAL_RCC_PWR_CLK_ENABLE();
  __HAL_RCC_BKP_CLK_ENABLE();
  PWR->CR |= PWR_CR_DBP;
  RCC->CSR |= RCC_CSR_LSION;
  for (uint32_t t0 = millis(); !(RCC->CSR & RCC_CSR_LSIRDY);) if (millis() - t0 > 50) return false;
  if ((RCC->BDCR & RCC_BDCR_RTCSEL) != RCC_BDCR_RTCSEL_LSI) {
    RCC->BDCR |= RCC_BDCR_BDRST;
    RCC->BDCR &= ~RCC_BDCR_BDRST;
    RCC->BDCR |= RCC_BDCR_RTCSEL_LSI;
  }
  RCC->BDCR |= RCC_BDCR_RTCEN;
  const uint32_t ticks = secs * 100;                 // 10 ms mỗi nhịp
  auto ready = [](uint32_t flag) {
    for (uint32_t t0 = millis(); !(RTC->CRL & flag);) if (millis() - t0 > 50) return false;
    return true;
  };
  RTC->CRL &= ~RTC_CRL_RSF;
  if (!ready(RTC_CRL_RSF) || !ready(RTC_CRL_RTOFF)) return false;
  RTC->CRL |= RTC_CRL_CNF;
  RTC->PRLH = 0;
  RTC->PRLL = 399;
  RTC->CNTH = 0;
  RTC->CNTL = 0;
  RTC->ALRH = ticks >> 16;
  RTC->ALRL = ticks & 0xFFFF;
  RTC->CRH = RTC_CRH_ALRIE;
  RTC->CRL &= ~RTC_CRL_ALRF;
  RTC->CRL &= ~RTC_CRL_CNF;
  if (!ready(RTC_CRL_RTOFF)) return false;
  EXTI->RTSR |= EXTI_RTSR_TR17;
  EXTI->PR = EXTI_PR_PR17;
  EXTI->IMR |= EXTI_IMR_MR17;
  NVIC_ClearPendingIRQ(RTC_Alarm_IRQn);
  NVIC_EnableIRQ(RTC_Alarm_IRQn);
  woke = false;
  return true;
}

enum Mode { RUN, SLOW, SLEEP, STOP, STANDBY };
static const char *const MODE_NAME[] = {"run", "slow", "sleep", "stop", "standby"};

static bool hold(Mode m, float secs)
{
  Dbg.flush();
  if (m == RUN) {
    delay(secs * 1000);
    return true;
  }
  if (m == SLOW) {                                   // lõi chạy thẳng 8 MHz, tắt PLL; UART và millis sai tốc độ tới khi khôi phục
    const bool hse = RCC->CFGR & RCC_CFGR_PLLSRC;
    const uint32_t div = SystemCoreClock / 8000000;
    RCC->CFGR = (RCC->CFGR & ~RCC_CFGR_SW) | (hse ? RCC_CFGR_SW_HSE : RCC_CFGR_SW_HSI);
    while ((RCC->CFGR & RCC_CFGR_SWS) != (hse ? RCC_CFGR_SWS_HSE : RCC_CFGR_SWS_HSI)) {}
    RCC->CR &= ~RCC_CR_PLLON;
    delay(secs * 1000 / div);
    SystemClock_Config();
    return true;
  }
  if (!setAlarm(secs)) return false;
  if (m == STANDBY) {
    PWR->CR |= PWR_CR_CWUF;
    HAL_PWR_EnterSTANDBYMode();                      // dậy bằng reset, không quay lại đây
  }
  HAL_SuspendTick();
  while (!woke) {
    __disable_irq();                                 // báo thức đến giữa lúc kiểm và WFI thì WFI vẫn thoát ngay
    if (!woke) {
      if (m == STOP) HAL_PWR_EnterSTOPMode(PWR_LOWPOWERREGULATOR_ON, PWR_STOPENTRY_WFI);
      else __WFI();
    }
    __enable_irq();
  }
  HAL_ResumeTick();
  if (m == STOP) SystemClock_Config();               // ra khỏi Stop chip chạy HSI 8 MHz
  return true;
}

static void inaConfig(TwoWire &w, uint16_t cfg)
{
  w.beginTransmission(0x40);
  w.write((uint8_t)0x00);
  w.write((uint8_t)(cfg >> 8));
  w.write((uint8_t)cfg);
  w.endTransmission();
}

static void oledPower(TwoWire &w, bool on)
{
  const uint8_t c[] = {0x00, (uint8_t)(on ? 0xAF : 0xAE)};
  w.beginTransmission(0x3C);
  w.write(c, sizeof c);
  w.endTransmission();
}

static bool oneMode(TwoWire &w, float rShunt, Mode m, float secs, float &ma)
{
  uint16_t raw;
  if (!hold(m, secs) || !regRead16(w, 0x40, 0x01, raw)) return false;
  ma = ina219Amp(raw, rShunt) * 1000;
  return true;
}

void powerCommand(const char *arg, TwoWire &w, float rShunt)
{
  const char *num = strchr(arg, ' ');
  const float secs = num ? parseNum(num) : 30;
  int one = -1;
  for (int m = RUN; m <= STANDBY; m++)
    if (!strncmp(arg, MODE_NAME[m], strlen(MODE_NAME[m]))) one = m;
  if ((*arg && one < 0) || secs < 1 || secs > 120) {
    Dbg.println("Cach dung: power (do het) | power run|slow|sleep|stop|standby <1..120 giay> (giu de do bang PPK2/DMM)");
    return;
  }
  digitalWrite(PIN_LED, !LED_ON);
  inaConfig(w, 0x07FD);                              // thang +-40 mV, chỉ đo shunt, trung bình 128 mẫu = 68 ms
  float ma = 0;
  if (one == STANDBY) {
    oledPower(w, false);
    Dbg.println("Standby, het gio chip tu reset");
    Dbg.println("KET QUA: 1 OK, 0 LOI");              // flash.py chờ dòng này; chip không quay lại để in
    hold(STANDBY, secs);
    report(false, "power", "RTC khong chay");
  } else if (one >= 0) {
    oledPower(w, false);
    const bool ok = oneMode(w, rShunt, (Mode)one, secs, ma);
    report(ok, MODE_NAME[one], ma, " mA (INA219, man hinh va LED tat)");
  } else {
    static const struct { Mode m; bool oled; const char *name; } ROW[] = {
      {RUN, true, "run 72 MHz, OLED bat"}, {RUN, false, "run 72 MHz, OLED tat"}, {SLOW, false, "run 8 MHz"}, {SLEEP, false, "sleep"}, {STOP, false, "stop"}};
    for (auto &r : ROW) {
      oledPower(w, r.oled);
      const bool ok = oneMode(w, rShunt, r.m, 1, ma);
      report(ok, r.name, ma, " mA");
    }
  }
  inaConfig(w, 0x399F);                              // mặc định của chip
  oledPower(w, true);
  flushInput();
}
