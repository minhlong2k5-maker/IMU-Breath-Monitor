#pragma once
#include <Arduino.h>

// LED_ON: mức logic làm LED sáng (theo schematic). UART debug của cả 3 mạch đều là USART1 PA9/PA10.
#if defined(BOARD_IMU)
  #include "pins_imu.h"
  #define BOARD_ID_STR "imu"
  #define PIN_LED    PIN_LED_STATUS
  #define LED_ON     HIGH
  #define PIN_DBG_TX PIN_UART1_TX
  #define PIN_DBG_RX PIN_UART1_RX
#elif defined(BOARD_P16)
  #include "pins_p16.h"
  #define BOARD_ID_STR "p16"
  #define PIN_LED    PIN_MCU_LED
  #define LED_ON     LOW
  #define PIN_DBG_TX PIN_COMM_UART2_TX   // tên net là UART2 nhưng nối vào USART1
  #define PIN_DBG_RX PIN_COMM_UART2_RX
#elif defined(BOARD_PH)
  #include "pins_ph.h"
  #define BOARD_ID_STR "ph"
  #define PIN_LED    PIN_MCU_LED
  #define LED_ON     LOW
  #define PIN_DBG_TX PIN_UART1_TX
  #define PIN_DBG_RX PIN_UART1_RX
#else
  #error "Chưa chọn mạch: build bằng env imu, p16 hoặc ph"
#endif

extern Uart Dbg;   // 115200 8N1

void boardBegin();           // LED + UART
void boardHeartbeat();       // gọi trong loop(): nháy LED, mỗi giây in 1 dòng nhận dạng
