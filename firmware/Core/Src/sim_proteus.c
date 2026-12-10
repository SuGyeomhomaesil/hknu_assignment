/**
 * Proteus 시뮬레이션 전용 코드  —  env:proteus (-DSIM_HSI) 에서만 컴파일된다.
 *
 * CubeMX 가 만들지 않는 사용자 파일이라 .ioc 로 다시 생성해도 지워지지 않는다.
 * 실보드 빌드(env:nucleo_f103rb)에서는 이 파일 전체가 빈 번역 단위가 된다.
 *
 *  - SystemClock_Config_Sim(): Proteus 회로에는 OSCIN 클럭(ST-LINK MCO)이 없어 HSE 바이패스가 실패하므로
 *    교수님 예제와 같이 HSI 8MHz /2 x PLL16 = SYSCLK 64MHz 로 기동한다.
 *    AHB /1 = 64MHz, APB1 /2 = 32MHz (타이머 x2 = 64MHz), APB2 /1 = 64MHz, ADC /6 = 10.67MHz
 *    TIM1 ARR, TIM3 PSC 는 main.c USER CODE (TIM1_Init 2, TIM3_Init 2) 에서 64MHz 에 맞게 다시 설정한다.
 *  - sim_diag_puts/hex(): USART2 레지스터를 직접 써서 HAL 상태, 인터럽트, SysTick 과 무관하게 한 줄을 보낸다.
 *    초기화 단계마다 "[SIM] ..." 을 찍어 멈춘 위치를 알 수 있게 한다 (Error_Handler, HardFault 에서도 사용).
 */
#include "main.h"

#ifdef SIM_HSI

void SystemClock_Config_Sim(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};
  RCC_PeriphCLKInitTypeDef PeriphClkInit = {0};

  /* RCC->CFGR.PLLSRC = 0 (HSI/2), PLLMUL = 1110 (x16) */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSI;
  RCC_OscInitStruct.HSIState = RCC_HSI_ON;
  RCC_OscInitStruct.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSI_DIV2;
  RCC_OscInitStruct.PLL.PLLMUL = RCC_PLL_MUL16;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
                              |RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV2;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;
  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_2) != HAL_OK)
  {
    Error_Handler();
  }

  PeriphClkInit.PeriphClockSelection = RCC_PERIPHCLK_ADC;
  PeriphClkInit.AdcClockSelection = RCC_ADCPCLK2_DIV6;
  if (HAL_RCCEx_PeriphCLKConfig(&PeriphClkInit) != HAL_OK)
  {
    Error_Handler();
  }
}

/* 호출할 때마다 현재 PCLK1 로 BRR 을 다시 계산한다 (클럭 설정 전 8MHz, 후 32MHz) */
void sim_diag_puts(const char *s)
{
  RCC->APB2ENR |= RCC_APB2ENR_IOPAEN;
  RCC->APB1ENR |= RCC_APB1ENR_USART2EN;
  (void)RCC->APB1ENR;
  GPIOA->CRL = (GPIOA->CRL & ~(0xFUL << 8)) | (0xBUL << 8);          /* PA2: AF 푸시풀 50MHz */
  uint32_t brr = (HAL_RCC_GetPCLK1Freq() + 57600U) / 115200U;
  if (USART2->BRR != brr || !(USART2->CR1 & USART_CR1_UE)) {
    USART2->CR1 = 0;
    USART2->BRR = brr;
    USART2->CR1 = USART_CR1_UE | USART_CR1_TE | USART_CR1_RE;
  }
  while (*s) {
    while (!(USART2->SR & USART_SR_TXE)) { }
    USART2->DR = (uint8_t)*s++;
  }
  while (!(USART2->SR & USART_SR_TC)) { }
}

void sim_diag_hex(const char *label, uint32_t v)
{
  char b[11] = "0x";
  for (int i = 0; i < 8; i++) b[2 + i] = "0123456789ABCDEF"[(v >> (28 - 4 * i)) & 0xFU];
  b[10] = 0;
  sim_diag_puts(label);
  sim_diag_puts(b);
}

#endif /* SIM_HSI */
