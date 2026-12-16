#include "board_config.h"

Uart Dbg(PIN_DBG_RX, PIN_DBG_TX);

// Thay cấu hình clock mặc định của core (chạy HSI): HSE 8 MHz x9 = 72 MHz.
// Thạch anh không chạy thì lùi về HSI 64 MHz để mạch vẫn sống và báo "clk=HSI".
extern "C" void SystemClock_Config(void)
{
  RCC_OscInitTypeDef osc = {};
  osc.OscillatorType = RCC_OSCILLATORTYPE_HSE;
  osc.HSEState = RCC_HSE_ON;
  osc.HSEPredivValue = RCC_HSE_PREDIV_DIV1;
  osc.PLL.PLLState = RCC_PLL_ON;
  osc.PLL.PLLSource = RCC_PLLSOURCE_HSE;
  osc.PLL.PLLMUL = RCC_PLL_MUL9;
  if (HAL_RCC_OscConfig(&osc) != HAL_OK) {
    osc = {};
    osc.OscillatorType = RCC_OSCILLATORTYPE_HSI;
    osc.HSIState = RCC_HSI_ON;
    osc.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
    osc.PLL.PLLState = RCC_PLL_ON;
    osc.PLL.PLLSource = RCC_PLLSOURCE_HSI_DIV2;
    osc.PLL.PLLMUL = RCC_PLL_MUL16;
    if (HAL_RCC_OscConfig(&osc) != HAL_OK) Error_Handler();
  }

  RCC_ClkInitTypeDef clk = {};
  clk.ClockType = RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
  clk.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  clk.AHBCLKDivider = RCC_SYSCLK_DIV1;
  clk.APB1CLKDivider = RCC_HCLK_DIV2;   // APB1 tối đa 36 MHz
  clk.APB2CLKDivider = RCC_HCLK_DIV1;
  if (HAL_RCC_ClockConfig(&clk, FLASH_LATENCY_2) != HAL_OK) Error_Handler();

  RCC_PeriphCLKInitTypeDef per = {};
  per.PeriphClockSelection = RCC_PERIPHCLK_ADC;
  per.AdcClockSelection = RCC_ADCPCLK2_DIV6;   // 12 MHz, ADC tối đa 14 MHz
  if (HAL_RCCEx_PeriphCLKConfig(&per) != HAL_OK) Error_Handler();
}

void boardBegin()
{
  digitalWrite(PIN_LED, !LED_ON);
  pinMode(PIN_LED, OUTPUT);
  Dbg.begin(115200);
}

void boardHeartbeat()
{
  static uint32_t last = 0;
  static bool on = false;
  if (millis() - last < 500) return;
  last = millis();
  on = !on;
  digitalWrite(PIN_LED, on ? LED_ON : !LED_ON);
  if (!on) return;
  // flash.py đọc "BOARD=" để xác nhận đúng firmware đang chạy.
  bool hse = (RCC->CFGR & RCC_CFGR_PLLSRC) != 0;
  Dbg.print("BOARD=" BOARD_ID_STR " clk=");
  Dbg.print(hse ? "HSE" : "HSI");
  Dbg.print(" mhz=");
  Dbg.print(SystemCoreClock / 1000000);
  Dbg.print(" up_s=");
  Dbg.println(millis() / 1000);
}
