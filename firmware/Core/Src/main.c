/* USER CODE BEGIN Header */
/**
 ******************************************************************************
 * @file           : main.c
 * @brief          : Main program body
 ******************************************************************************
 * @attention
 *
 * Copyright (c) 2026 STMicroelectronics.
 * All rights reserved.
 *
 * This software is licensed under terms that can be found in the LICENSE file
 * in the root directory of this software component.
 * If no LICENSE file comes with this software, it is provided AS-IS.
 *
 ******************************************************************************
 */
/**
 * ADC-PWM-UART 제어기  —  [계층: HAL]  Nucleo-F103RB (Proteus: STM32F103C8)
 *
 * 클럭 (과제 기준)
 *   HSE 8MHz (Nucleo: ST-LINK MCO 바이패스) x PLL9 = SYSCLK 72MHz
 *   AHB /1 = 72MHz, APB1 /2 = 36MHz (APB1 타이머 x2 = 72MHz), APB2 /1 = 72MHz
 *   RCC->CR.HSEBYP = 1, HSEON = 1, RCC->CFGR.PLLSRC = 1, PLLMUL = 0111(x9), PPRE1 = 100, PPRE2 = 000, SW = 10
 *   FLASH->ACR.LATENCY = 2 (48MHz < SYSCLK <= 72MHz)
 *
 * Proteus 빌드 (PlatformIO env:proteus, -DSIM_HSI)
 *   Proteus 회로에는 OSCIN 클럭이 없어 HSE 바이패스 기동이 실패한다 -> HSI 8MHz /2 x PLL16 = SYSCLK 64MHz (HSI 로 낼 수 있는 최대)
 *   AHB /1 = 64MHz, APB1 /2 = 32MHz (타이머 x2 = 64MHz), APB2 /1 = 64MHz, ADC /6 = 10.67MHz
 *   TIM1 ARR, TIM3 PSC 를 SYSCLK_HZ 에서 계산해 PWM 20kHz, TRGO 1kHz 를 그대로 유지한다
 */
/* USER CODE END Header */
/* Includes ------------------------------------------------------------------*/
#include "main.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */
typedef struct {
  uint16_t avg[2];                           /* CH0, CH1 의 100 샘플 평균 (0..4095) */
  uint16_t min0, max0;                       /* CH0 최소/최대: 입력 파형 진폭 확인용 */
  uint32_t seq;                              /* 블록 번호 (100ms 마다 +1) */
} adc_block_t;

typedef enum { MODE_AUTO = 0, MODE_MANUAL = 1 } ctrl_mode_t;
/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
#ifdef SIM_HSI
#define SYSCLK_HZ       64000000U            /* Proteus: HSI/2 x 16 */
#else
#define SYSCLK_HZ       72000000U            /* 실보드: HSE 바이패스 x 9 */
#endif
#define PWM_HZ          20000U
#define PWM_ARR         (SYSCLK_HZ / PWM_HZ - 1U)   /* TIM1: 72MHz / (0+1)(3599+1) = 20kHz (Proteus: 3199) */
#define PWM_PERIOD      (PWM_ARR + 1U)       /* 3600 카운트 = 듀티 분해능 1/3600 (약 11.8bit) */
#define TIM3_PSC        (SYSCLK_HZ / 1000000U - 1U) /* TIM3: 타이머 클럭 -> 1MHz (실보드 71, Proteus 63) */
#ifndef SIM_HSI
/* 실보드 값은 CubeMX(.ioc) 가 MX_TIMx_Init 에 쓰는 값과 같아야 한다. .ioc 를 바꾸면 여기서 빌드가 멈춘다 */
_Static_assert(PWM_ARR == 3599U, "PWM_ARR != TIM1.Period(.ioc)");
_Static_assert(TIM3_PSC == 71U, "TIM3_PSC != TIM3.Prescaler(.ioc)");
#endif

#define N_CH            2U                   /* CH0(PA0) 제어 입력, CH1(PA1) PWM RC 되읽기 */
#define N_SCAN_HALF     100U                 /* 반 버퍼당 스캔 수: 100 / 1kHz = 100ms 마다 콜백 */
#define ADC_BUF_LEN     (N_CH * N_SCAN_HALF * 2U)   /* 2ch x 100 x 2(절반) = 400 half-word */
#define ADC_FULL        4095U
#define VDDA_MV         3300U

#define BTN_DEBOUNCE_MS 200U
#define TX_BUF_LEN      128U
#define DUTY_STEP_CCR   (PWM_PERIOD / 10U)   /* '+'/'-' 한 번에 10% (360 카운트) */
/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
ADC_HandleTypeDef hadc1;
DMA_HandleTypeDef hdma_adc1;

IWDG_HandleTypeDef hiwdg;

TIM_HandleTypeDef htim1;
TIM_HandleTypeDef htim3;

UART_HandleTypeDef huart2;
DMA_HandleTypeDef hdma_usart2_tx;

/* USER CODE BEGIN PV */
static uint32_t reset_csr;                   /* 부팅 시 RCC->CSR 사본 (리셋 원인) */

static uint16_t adc_buf[ADC_BUF_LEN];        /* [ch0, ch1, ch0, ch1, ...] 인터리브, DMA 원형 */
static volatile adc_block_t blk;             /* DMA 콜백이 채우고 main 이 읽는다 */
static volatile uint8_t blk_ready;           /* 새 블록 도착 플래그 */
static volatile ctrl_mode_t mode = MODE_AUTO; /* B1 으로 전환 */
static volatile uint8_t mode_changed;
#ifdef SIM_HSI
static volatile uint32_t sim_btn_irq, sim_btn_skip_lvl, sim_btn_skip_deb;  /* Proteus 버튼 진단 */
static volatile char sim_mode_src = '?';     /* 마지막 모드 변경 원인: B=버튼, a/m/0..9=UART 명령 */
#define SIM_MODE_SRC(c) (sim_mode_src = (c))
#else
#define SIM_MODE_SRC(c) ((void)0)
#endif
static volatile uint16_t manual_ccr = PWM_PERIOD / 2U;  /* MANUAL 모드 듀티 (기본 50%) */

static char tx_buf[TX_BUF_LEN];              /* DMA 전송 중에는 바꾸면 안 되므로 전용 버퍼 */
static volatile uint8_t tx_busy;             /* HAL_UART_Transmit_DMA ~ TxCpltCallback 사이 1 */
static uint32_t tx_drop;                     /* 이전 전송이 안 끝나 버린 텔레메트리 줄 수 */
static uint8_t rx_byte;                      /* USART2 RX 인터럽트 1바이트 수신 */
static volatile char rx_cmd;                 /* main 루프가 처리할 명령 문자 (0 = 없음) */
static volatile uint8_t wdt_test;            /* 1 이면 IWDG 리프레시를 멈춰 리셋을 일부러 일으킨다 */
/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_DMA_Init(void);
static void MX_ADC1_Init(void);
static void MX_TIM1_Init(void);
static void MX_TIM3_Init(void);
static void MX_USART2_UART_Init(void);
static void MX_IWDG_Init(void);
/* USER CODE BEGIN PFP */

/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */
/* 블로킹 printf: 부팅 메시지, 명령 응답 등 드물게 쓰는 출력용. 115200bps 에서 1문자 = 10bit = 86.8us
 * DMA 텔레메트리가 전송 중이면(gState != READY) 끝날 때까지 최대 20ms 기다린 뒤 보낸다 */
static void uart_printf(const char *fmt, ...)
{
  char buf[128];
  uint32_t t0 = HAL_GetTick();
  while (huart2.gState != HAL_UART_STATE_READY && HAL_GetTick() - t0 < 20U) { }
  va_list ap;
  va_start(ap, fmt);
  int n = vsnprintf(buf, sizeof buf, fmt, ap);
  va_end(ap);
  if (n < 0) return;
  if (n > (int)sizeof buf - 1) n = sizeof buf - 1;
  HAL_UART_Transmit(&huart2, (uint8_t *)buf, (uint16_t)n, 100);
}

static inline uint32_t adc_to_mv(uint32_t raw) { return raw * VDDA_MV / ADC_FULL; }

/* 반 버퍼(100 스캔)의 채널별 평균, CH0 최소/최대. DMA ISR 문맥 -> 짧게 (200 샘플 합산, 수 us) */
static void process_half(const uint16_t *p)
{
  uint32_t sum0 = 0, sum1 = 0;
  uint16_t mn = 0xFFFF, mx = 0;
  for (uint32_t i = 0; i < N_SCAN_HALF; i++) {
    uint16_t v0 = p[i * N_CH + 0];
    sum0 += v0;
    sum1 += p[i * N_CH + 1];
    if (v0 < mn) mn = v0;
    if (v0 > mx) mx = v0;
  }
  blk.avg[0] = (uint16_t)(sum0 / N_SCAN_HALF);
  blk.avg[1] = (uint16_t)(sum1 / N_SCAN_HALF);
  blk.min0 = mn;
  blk.max0 = mx;
  blk.seq++;
  blk_ready = 1;
  if (!wdt_test)                                          /* IWDG 시험 중에는 main 이 PB10 을 High 로 고정 */
    HAL_GPIO_TogglePin(MARK_BLK_GPIO_Port, MARK_BLK_Pin); /* PB10: 100ms 마다 토글 -> 5Hz 구형파 */
}

/* AUTO: ADC 12bit(0..4095) -> CCR(0..3599) 선형 사상. CCR = avg x 3600 / 4096
 * 4095 -> 3599 (99.97%), 2048 -> 1800 (50%), 0 -> 0 (0%) */
static inline uint32_t adc_to_ccr(uint32_t raw) { return raw * PWM_PERIOD / (ADC_FULL + 1U); }

/* 텔레메트리 한 줄 (CSV 형 key=value). mV, 듀티는 0.1% 단위 정수 연산 (FPU 없음, printf 실수 미사용) */
static int format_telemetry(char *buf, size_t len, const adc_block_t *b, uint32_t ccr)
{
  uint32_t t_ds   = b->seq;                                  /* 블록 1개 = 0.1s */
  uint32_t ch0    = adc_to_mv(b->avg[0]);
  uint32_t ch1    = adc_to_mv(b->avg[1]);
  uint32_t duty_x10 = ccr * 1000U / PWM_PERIOD;              /* 0.1% 단위 */
  int32_t  fb_exp = (int32_t)(ccr * VDDA_MV / PWM_PERIOD);   /* RC 평균 기대값 = D x 3.3V */
  return snprintf(buf, len,
                  "t=%lu.%lu,mode=%c,ch0=%lu,ch1=%lu,min0=%lu,max0=%lu,duty=%lu.%lu,ccr=%lu,fb_err=%ld\r\n",
                  (unsigned long)(t_ds / 10U), (unsigned long)(t_ds % 10U),
                  mode == MODE_AUTO ? 'A' : 'M',
                  (unsigned long)ch0, (unsigned long)ch1,
                  (unsigned long)adc_to_mv(b->min0), (unsigned long)adc_to_mv(b->max0),
                  (unsigned long)(duty_x10 / 10U), (unsigned long)(duty_x10 % 10U),
                  (unsigned long)ccr, (long)((int32_t)ch1 - fb_exp));
}

static void print_help(void)
{
  uart_printf("cmd: a=AUTO m=MANUAL +/-=duty 10%% 0..9=duty x10%% s=status w=IWDG test ?=help\r\n");
}

/* UART 1문자 명령 처리 (main 문맥) */
static void handle_cmd(char c)
{
  switch (c) {
  case 'a': case 'A': mode = MODE_AUTO;   mode_changed = 1; SIM_MODE_SRC(c); break;
  case 'm': case 'M': mode = MODE_MANUAL; mode_changed = 1; SIM_MODE_SRC(c); break;
  case '+':
    manual_ccr = (manual_ccr + DUTY_STEP_CCR > PWM_ARR) ? PWM_ARR : manual_ccr + DUTY_STEP_CCR;
    uart_printf("manual ccr=%u\r\n", manual_ccr);
    break;
  case '-':
    manual_ccr = (manual_ccr < DUTY_STEP_CCR) ? 0 : manual_ccr - DUTY_STEP_CCR;
    uart_printf("manual ccr=%u\r\n", manual_ccr);
    break;
  case 's': case 'S':
    uart_printf("status: mode=%s manual_ccr=%u tx_drop=%lu\r\n",
                mode == MODE_AUTO ? "AUTO" : "MANUAL", manual_ccr, (unsigned long)tx_drop);
    break;
  case 'w': case 'W':
    /* 고장 주입: 리프레시를 멈춘다 -> 약 0.5s (LSI 편차 0.33~0.67s) 뒤 IWDG 리셋 -> 부팅 메시지 "reset cause: IWDG"
     * 리셋 직전 시각을 남기려고 PB10 을 High 로 고정 -> AD2 로 PB10 High 시작 ~ PB0 마커 끊김 까지 = 타임아웃 */
    wdt_test = 1;
    uart_printf("IWDG test: refresh stopped at t=%lu ms\r\n", (unsigned long)HAL_GetTick());
    break;
  case '?': print_help(); break;
  default:
    if (c >= '0' && c <= '9') {              /* '5' -> 50% */
      manual_ccr = (uint16_t)((c - '0') * DUTY_STEP_CCR);
      if (mode != MODE_MANUAL) { mode = MODE_MANUAL; mode_changed = 1; SIM_MODE_SRC(c); }
      uart_printf("manual ccr=%u\r\n", manual_ccr);
    }
    break;
  }
}

static const char *reset_cause_str(uint32_t csr)
{
  if (csr & RCC_CSR_IWDGRSTF) return "IWDG";
  if (csr & RCC_CSR_WWDGRSTF) return "WWDG";
  if (csr & RCC_CSR_SFTRSTF)  return "SOFTWARE";
  if (csr & RCC_CSR_PORRSTF)  return "POWER-ON";
  if (csr & RCC_CSR_PINRSTF)  return "NRST PIN";
  return "UNKNOWN";
}
/* USER CODE END 0 */

/**
  * @brief  The application entry point.
  * @retval int
  */
int main(void)
{

  /* USER CODE BEGIN 1 */
  adc_block_t b;
  uint32_t led_tick = 0, led_period;
  uint32_t ccr;
  /* USER CODE END 1 */

  /* MCU Configuration--------------------------------------------------------*/

  /* Reset of all peripherals, Initializes the Flash interface and the Systick. */
  HAL_Init();

  /* USER CODE BEGIN Init */
  SIM_STAGE("reset, HSI 8MHz -> SystemClock_Config_Sim");
  reset_csr = RCC->CSR;                      /* 리셋 원인 플래그 보관 후 지운다 (RCC->CSR.RMVF = 1) */
  __HAL_RCC_CLEAR_RESET_FLAGS();
  /* 클럭 설정 호출은 USER CODE 안에서 한다 (.ioc: SystemClock_Config 호출 자동 생성 끔).
   * 실보드: CubeMX 생성 SystemClock_Config() (HSE 바이패스 x9 = 72MHz)
   * Proteus: SystemClock_Config_Sim() (HSI/2 x16 = 64MHz, sim_proteus.c) */
#ifdef SIM_HSI
  SystemClock_Config_Sim();
#else
  SystemClock_Config();
#endif
  /* USER CODE END Init */

  /* USER CODE BEGIN SysInit */
  SIM_STAGE("clock ok -> GPIO, DMA");
#ifndef SIM_HSI
  __HAL_DBGMCU_FREEZE_IWDG();                /* DBGMCU->CR.DBG_IWDG_STOP = 1: 디버거로 멈췄을 때 리셋되지 않게 */
#endif                                       /* Proteus 모델은 DBGMCU 를 지원하지 않을 수 있고, 디버거 정지도 없으므로 생략 */
  /* USER CODE END SysInit */

  /* Initialize all configured peripherals */
  MX_GPIO_Init();
  MX_DMA_Init();
  MX_ADC1_Init();
  MX_TIM1_Init();
  MX_TIM3_Init();
  MX_USART2_UART_Init();
  MX_IWDG_Init();
  /* USER CODE BEGIN 2 */
  uart_printf("\r\n=== ADC-PWM-UART controller ===\r\n");
  uart_printf("reset cause: %s (CSR=0x%08lX)\r\n", reset_cause_str(reset_csr), (unsigned long)reset_csr);
  uart_printf("SYSCLK=%lu Hz, PCLK1=%lu Hz, PCLK2=%lu Hz\r\n",
              (unsigned long)HAL_RCC_GetSysClockFreq(),
              (unsigned long)HAL_RCC_GetPCLK1Freq(),
              (unsigned long)HAL_RCC_GetPCLK2Freq());

  /* PWM 시작: TIM1->CCER.CC1E = 1, TIM1->BDTR.MOE = 1 (고급 타이머는 MOE 가 있어야 핀으로 나간다), TIM1->CR1.CEN = 1 */
  if (HAL_TIM_PWM_Start(&htim1, TIM_CHANNEL_1) != HAL_OK) Error_Handler();
  uart_printf("PWM: TIM1_CH1(PA8) %lu Hz, ARR=%lu, CCR1=%lu\r\n",
              (unsigned long)(HAL_RCC_GetPCLK2Freq() / (htim1.Init.Prescaler + 1U) / PWM_PERIOD),
              (unsigned long)PWM_ARR, (unsigned long)__HAL_TIM_GET_COMPARE(&htim1, TIM_CHANNEL_1));

  /* ADC: 교정(CR2.CAL) -> DMA 원형 시작(CR2.DMA = 1, ADON) -> TIM3 시작(트리거 공급, CR1.CEN = 1) 순서.
   * TIM3 를 먼저 켜면 DMA 준비 전에 변환이 시작돼 첫 샘플이 버려질 수 있다 */
  if (HAL_ADCEx_Calibration_Start(&hadc1) != HAL_OK) Error_Handler();
  if (HAL_ADC_Start_DMA(&hadc1, (uint32_t *)adc_buf, ADC_BUF_LEN) != HAL_OK) Error_Handler();
  /* TIM3 업데이트 인터럽트(DIER.UIE = 1)도 켠다: 샘플링 시점마다 PB0 토글 (AD2 로 1kHz 확인용) */
  if (HAL_TIM_Base_Start_IT(&htim3) != HAL_OK) Error_Handler();
  uart_printf("ADC: TIM3 TRGO %lu Hz, %lu ch scan, DMA buf %lu\r\n",
              (unsigned long)(2U * HAL_RCC_GetPCLK1Freq() / (htim3.Init.Prescaler + 1U) / (htim3.Init.Period + 1U)),
              (unsigned long)N_CH, (unsigned long)ADC_BUF_LEN);
  print_help();

  /* 명령 수신: USART2->CR1.RXNEIE = 1, 1바이트 받을 때마다 HAL_UART_RxCpltCallback */
  if (HAL_UART_Receive_IT(&huart2, &rx_byte, 1) != HAL_OK) Error_Handler();
  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
    if (blk_ready) {
      __disable_irq();                       /* 구조체 복사 중 DMA 콜백이 덮어쓰지 않도록 */
      b = *(adc_block_t *)&blk;
      blk_ready = 0;
      __enable_irq();

      /* 연계: ADC 평균 -> PWM 듀티 (AUTO) 또는 UART/버튼으로 정한 값 (MANUAL) */
      ccr = (mode == MODE_AUTO) ? adc_to_ccr(b.avg[0]) : manual_ccr;
      if (ccr > PWM_ARR) ccr = PWM_ARR;
      __HAL_TIM_SET_COMPARE(&htim1, TIM_CHANNEL_1, ccr);     /* TIM1->CCR1, OC1PE = 1 이라 다음 PWM 주기부터 반영 */

      /* IWDG 리프레시는 "새 ADC 블록이 실제로 도착했을 때"만 한다 (IWDG->KR = 0xAAAA).
       * TIM3 트리거, ADC 변환, DMA 전송, DMA 인터럽트, main 루프 중 하나라도 멈추면 블록이 안 와서 0.5s 뒤 리셋된다 */
      if (!wdt_test) HAL_IWDG_Refresh(&hiwdg);

      /* 100ms 마다 텔레메트리. DMA1 CH7 이 전송하므로 CPU 는 기다리지 않는다
       * (약 90자 x 86.8us = 7.8ms 동안 블로킹하던 것을 제거). 이전 전송이 남아 있으면 이번 줄은 버린다 */
      if (!tx_busy && huart2.gState == HAL_UART_STATE_READY) {
        int n = format_telemetry(tx_buf, sizeof tx_buf, &b, ccr);
        if (n > (int)sizeof tx_buf - 1) n = sizeof tx_buf - 1;
        if (n > 0) {
          tx_busy = 1;
          if (HAL_UART_Transmit_DMA(&huart2, (uint8_t *)tx_buf, (uint16_t)n) != HAL_OK) tx_busy = 0;
        }
      } else {
        tx_drop++;
      }
    }

    if (rx_cmd) {
      char c = rx_cmd;
      rx_cmd = 0;
      handle_cmd(c);
    }

    if (mode_changed) {
      mode_changed = 0;
      uart_printf("mode -> %s\r\n", mode == MODE_AUTO ? "AUTO" : "MANUAL");
#ifdef SIM_HSI
      uart_printf("[SIM] src=%c btn_irq=%lu skip_level=%lu skip_debounce=%lu\r\n", sim_mode_src,
                  (unsigned long)sim_btn_irq, (unsigned long)sim_btn_skip_lvl, (unsigned long)sim_btn_skip_deb);
#endif
    }

    /* LD2: AUTO 1Hz 점멸, MANUAL 4Hz 점멸, IWDG 시험 중 계속 켜짐 */
    if (wdt_test) {
      HAL_GPIO_WritePin(LD2_GPIO_Port, LD2_Pin, GPIO_PIN_SET);
      HAL_GPIO_WritePin(MARK_BLK_GPIO_Port, MARK_BLK_Pin, GPIO_PIN_SET);
      continue;
    }
    led_period = (mode == MODE_AUTO) ? 500U : 125U;
    if (HAL_GetTick() - led_tick >= led_period) {
      led_tick = HAL_GetTick();
      HAL_GPIO_TogglePin(LD2_GPIO_Port, LD2_Pin);
    }
  }
  /* USER CODE END 3 */
}

/**
  * @brief System Clock Configuration
  * @retval None
  */
void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};
  RCC_PeriphCLKInitTypeDef PeriphClkInit = {0};

  /** Initializes the RCC Oscillators according to the specified parameters
  * in the RCC_OscInitTypeDef structure.
  */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSE;
  RCC_OscInitStruct.HSEState = RCC_HSE_BYPASS;
  RCC_OscInitStruct.HSEPredivValue = RCC_HSE_PREDIV_DIV1;
  RCC_OscInitStruct.HSIState = RCC_HSI_ON;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSE;
  RCC_OscInitStruct.PLL.PLLMUL = RCC_PLL_MUL9;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  /** Initializes the CPU, AHB and APB buses clocks
  */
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

/**
  * @brief ADC1 Initialization Function
  * @param None
  * @retval None
  */
static void MX_ADC1_Init(void)
{

  /* USER CODE BEGIN ADC1_Init 0 */
  SIM_STAGE("init ADC1");

  /* USER CODE END ADC1_Init 0 */

  ADC_ChannelConfTypeDef sConfig = {0};

  /* USER CODE BEGIN ADC1_Init 1 */

  /* USER CODE END ADC1_Init 1 */

  /** Common config
  */
  hadc1.Instance = ADC1;
  hadc1.Init.ScanConvMode = ADC_SCAN_ENABLE;
  hadc1.Init.ContinuousConvMode = DISABLE;
  hadc1.Init.DiscontinuousConvMode = DISABLE;
  hadc1.Init.ExternalTrigConv = ADC_EXTERNALTRIGCONV_T3_TRGO;
  hadc1.Init.DataAlign = ADC_DATAALIGN_RIGHT;
  hadc1.Init.NbrOfConversion = 2;
  if (HAL_ADC_Init(&hadc1) != HAL_OK)
  {
    Error_Handler();
  }

  /** Configure Regular Channel
  */
  sConfig.Channel = ADC_CHANNEL_0;
  sConfig.Rank = ADC_REGULAR_RANK_1;
  sConfig.SamplingTime = ADC_SAMPLETIME_55CYCLES_5;
  if (HAL_ADC_ConfigChannel(&hadc1, &sConfig) != HAL_OK)
  {
    Error_Handler();
  }

  /** Configure Regular Channel
  */
  sConfig.Channel = ADC_CHANNEL_1;
  sConfig.Rank = ADC_REGULAR_RANK_2;
  if (HAL_ADC_ConfigChannel(&hadc1, &sConfig) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN ADC1_Init 2 */
  /* ADC 클럭 = PCLK2 72MHz / 6 = 12MHz (RCC->CFGR.ADCPRE = 10, 상한 14MHz. /4 = 18MHz 는 초과)
   * 변환 시간 = (55.5 + 12.5) / 12MHz = 5.67us/채널, 2채널 스캔 11.3us (1ms 주기의 1.1%)
   * ADC1->CR1.SCAN = 1, CR2.CONT = 0 (트리거 1회 = 스캔 1회), CR2.EXTSEL = 100 (TIM3_TRGO), CR2.EXTTRIG = 1
   * ADC1->SQR1.L = 0001 (2변환), SQR3.SQ1 = 0, SQ2 = 1, SMPR2.SMP0 = SMP1 = 101 (55.5 cycles)
   * CR2.DMA = 1 은 HAL_ADC_Start_DMA() 가 설정 */
  /* USER CODE END ADC1_Init 2 */

}

/**
  * @brief IWDG Initialization Function
  * @param None
  * @retval None
  */
static void MX_IWDG_Init(void)
{

  /* USER CODE BEGIN IWDG_Init 0 */
  SIM_STAGE("init IWDG");

  /* USER CODE END IWDG_Init 0 */

  /* USER CODE BEGIN IWDG_Init 1 */

  /* USER CODE END IWDG_Init 1 */
  hiwdg.Instance = IWDG;
  hiwdg.Init.Prescaler = IWDG_PRESCALER_32;
  hiwdg.Init.Reload = 624;
  if (HAL_IWDG_Init(&hiwdg) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN IWDG_Init 2 */
  /* IWDG (LSI 공칭 40kHz, 실제 30~60kHz): t = 4 x 2^PR x (RLR+1) / f_LSI = 32 x 625 / 40000 = 0.5s (0.33~0.67s)
   *   IWDG->KR = 0xCCCC (시작, LSI 자동 ON), 0x5555 (PR/RLR 쓰기 허용), IWDG->PR = 011 (/32), IWDG->RLR = 624
   *   리프레시 주기 100ms (ADC 블록) 는 최소 타임아웃 0.33s 의 1/3 이하 -> 정상 동작 중에는 리셋되지 않는다
   *   HAL_IWDG_Init() 은 호출 즉시 워치독을 시작하므로, 초기화 순서상 마지막에 둔다 (첫 블록은 시작 후 100ms 에 도착) */
  /* USER CODE END IWDG_Init 2 */

}

/**
  * @brief TIM1 Initialization Function
  * @param None
  * @retval None
  */
static void MX_TIM1_Init(void)
{

  /* USER CODE BEGIN TIM1_Init 0 */
  SIM_STAGE("init TIM1");

  /* USER CODE END TIM1_Init 0 */

  TIM_ClockConfigTypeDef sClockSourceConfig = {0};
  TIM_MasterConfigTypeDef sMasterConfig = {0};
  TIM_OC_InitTypeDef sConfigOC = {0};
  TIM_BreakDeadTimeConfigTypeDef sBreakDeadTimeConfig = {0};

  /* USER CODE BEGIN TIM1_Init 1 */

  /* USER CODE END TIM1_Init 1 */
  htim1.Instance = TIM1;
  htim1.Init.Prescaler = 0;
  htim1.Init.CounterMode = TIM_COUNTERMODE_UP;
  htim1.Init.Period = 3599;
  htim1.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
  htim1.Init.RepetitionCounter = 0;
  htim1.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_ENABLE;
  if (HAL_TIM_Base_Init(&htim1) != HAL_OK)
  {
    Error_Handler();
  }
  sClockSourceConfig.ClockSource = TIM_CLOCKSOURCE_INTERNAL;
  if (HAL_TIM_ConfigClockSource(&htim1, &sClockSourceConfig) != HAL_OK)
  {
    Error_Handler();
  }
  if (HAL_TIM_PWM_Init(&htim1) != HAL_OK)
  {
    Error_Handler();
  }
  sMasterConfig.MasterOutputTrigger = TIM_TRGO_RESET;
  sMasterConfig.MasterSlaveMode = TIM_MASTERSLAVEMODE_DISABLE;
  if (HAL_TIMEx_MasterConfigSynchronization(&htim1, &sMasterConfig) != HAL_OK)
  {
    Error_Handler();
  }
  sConfigOC.OCMode = TIM_OCMODE_PWM1;
  sConfigOC.Pulse = 1800;
  sConfigOC.OCPolarity = TIM_OCPOLARITY_HIGH;
  sConfigOC.OCNPolarity = TIM_OCNPOLARITY_HIGH;
  sConfigOC.OCFastMode = TIM_OCFAST_DISABLE;
  sConfigOC.OCIdleState = TIM_OCIDLESTATE_RESET;
  sConfigOC.OCNIdleState = TIM_OCNIDLESTATE_RESET;
  if (HAL_TIM_PWM_ConfigChannel(&htim1, &sConfigOC, TIM_CHANNEL_1) != HAL_OK)
  {
    Error_Handler();
  }
  sBreakDeadTimeConfig.OffStateRunMode = TIM_OSSR_DISABLE;
  sBreakDeadTimeConfig.OffStateIDLEMode = TIM_OSSI_DISABLE;
  sBreakDeadTimeConfig.LockLevel = TIM_LOCKLEVEL_OFF;
  sBreakDeadTimeConfig.DeadTime = 0;
  sBreakDeadTimeConfig.BreakState = TIM_BREAK_DISABLE;
  sBreakDeadTimeConfig.BreakPolarity = TIM_BREAKPOLARITY_HIGH;
  sBreakDeadTimeConfig.AutomaticOutput = TIM_AUTOMATICOUTPUT_DISABLE;
  if (HAL_TIMEx_ConfigBreakDeadTime(&htim1, &sBreakDeadTimeConfig) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN TIM1_Init 2 */
#ifdef SIM_HSI
  /* Proteus(64MHz): 위 CubeMX 값(72MHz 기준 ARR 3599, CCR 1800)을 20kHz 가 되도록 바꾼다 */
  __HAL_TIM_SET_AUTORELOAD(&htim1, PWM_ARR);                   /* ARR = 3199, htim1.Init.Period 도 갱신 */
  __HAL_TIM_SET_COMPARE(&htim1, TIM_CHANNEL_1, PWM_PERIOD / 2U);
  htim1.Instance->EGR = TIM_EGR_UG;                            /* 프리로드(ARR, CCR1) 즉시 반영 */
  __HAL_TIM_CLEAR_FLAG(&htim1, TIM_FLAG_UPDATE);
#endif
  /* TIM1 (APB2 = 72MHz, x1): PSC = 0 -> 72MHz, ARR = 3599 -> f_PWM = 72MHz / 3600 = 20kHz
   *   TIM1->CCMR1.OC1M = 110 (PWM 모드 1: CNT < CCR1 이면 High), OC1PE = 1 (CCR 프리로드, 다음 주기 반영)
   *   TIM1->CR1.ARPE = 1, TIM1->CCER.CC1E = 1, CC1P = 0 (High 활성)
   *   듀티 D(%) -> CCR1 = D x 3600 / 100.  초기값 CCR1 = 1800 (50%)
   *   TIM1->BDTR.MOE = 1 은 HAL_TIM_PWM_Start() 가 켠다 (__HAL_TIM_MOE_ENABLE). DTG = 0, BKE = 0 */
  /* USER CODE END TIM1_Init 2 */
  HAL_TIM_MspPostInit(&htim1);

}

/**
  * @brief TIM3 Initialization Function
  * @param None
  * @retval None
  */
static void MX_TIM3_Init(void)
{

  /* USER CODE BEGIN TIM3_Init 0 */
  SIM_STAGE("init TIM3");

  /* USER CODE END TIM3_Init 0 */

  TIM_ClockConfigTypeDef sClockSourceConfig = {0};
  TIM_MasterConfigTypeDef sMasterConfig = {0};

  /* USER CODE BEGIN TIM3_Init 1 */

  /* USER CODE END TIM3_Init 1 */
  htim3.Instance = TIM3;
  htim3.Init.Prescaler = 71;
  htim3.Init.CounterMode = TIM_COUNTERMODE_UP;
  htim3.Init.Period = 999;
  htim3.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
  htim3.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;
  if (HAL_TIM_Base_Init(&htim3) != HAL_OK)
  {
    Error_Handler();
  }
  sClockSourceConfig.ClockSource = TIM_CLOCKSOURCE_INTERNAL;
  if (HAL_TIM_ConfigClockSource(&htim3, &sClockSourceConfig) != HAL_OK)
  {
    Error_Handler();
  }
  sMasterConfig.MasterOutputTrigger = TIM_TRGO_UPDATE;
  sMasterConfig.MasterSlaveMode = TIM_MASTERSLAVEMODE_DISABLE;
  if (HAL_TIMEx_MasterConfigSynchronization(&htim3, &sMasterConfig) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN TIM3_Init 2 */
#ifdef SIM_HSI
  /* Proteus(64MHz): PSC 71 -> 63 으로 바꿔 타이머 클럭 1MHz, TRGO 1kHz 유지 */
  __HAL_TIM_SET_PRESCALER(&htim3, TIM3_PSC);
  htim3.Init.Prescaler = TIM3_PSC;
  htim3.Instance->EGR = TIM_EGR_UG;                            /* PSC 는 업데이트 때 반영되므로 즉시 적용 (ADC 는 아직 꺼져 있음) */
  __HAL_TIM_CLEAR_FLAG(&htim3, TIM_FLAG_UPDATE);               /* UIE 를 켤 때 바로 인터럽트가 나지 않게 */
#endif
  /* TIM3 (APB1 = 36MHz, APB1 분주 /2 이므로 타이머 클럭 x2 = 72MHz)
   *   PSC = 71 -> 1MHz, ARR = 999 -> 72MHz / (72 x 1000) = 1kHz 업데이트 이벤트
   *   TIM3->CR2.MMS = 010 (업데이트 -> TRGO -> ADC1 외부 트리거). 트리거 1회에 CH0, CH1 스캔 -> 채널당 1kHz */
  /* USER CODE END TIM3_Init 2 */

}

/**
  * @brief USART2 Initialization Function
  * @param None
  * @retval None
  */
static void MX_USART2_UART_Init(void)
{

  /* USER CODE BEGIN USART2_Init 0 */
  SIM_STAGE("init USART2");

  /* USER CODE END USART2_Init 0 */

  /* USER CODE BEGIN USART2_Init 1 */

  /* USER CODE END USART2_Init 1 */
  huart2.Instance = USART2;
  huart2.Init.BaudRate = 115200;
  huart2.Init.WordLength = UART_WORDLENGTH_8B;
  huart2.Init.StopBits = UART_STOPBITS_1;
  huart2.Init.Parity = UART_PARITY_NONE;
  huart2.Init.Mode = UART_MODE_TX_RX;
  huart2.Init.HwFlowCtl = UART_HWCONTROL_NONE;
  huart2.Init.OverSampling = UART_OVERSAMPLING_16;
  if (HAL_UART_Init(&huart2) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN USART2_Init 2 */
  /* TX 는 DMA1_Channel7 (USART2_TX 고정 배정), CR3.DMAT = 1 은 HAL_UART_Transmit_DMA() 가 켠다
   * USART2 (APB1 = 36MHz): USARTDIV = 36e6 / (16 x 115200) = 19.53 -> BRR = 0x0138 (19 + 8/16 = 19.5)
   *   실제 보율 = 36e6 / (16 x 19.5) = 115385 bps (+0.16%).  CR1.M = 0 (8bit), PCE = 0, CR2.STOP = 00 -> 8N1 */
  /* USER CODE END USART2_Init 2 */

}

/**
  * Enable DMA controller clock
  */
static void MX_DMA_Init(void)
{

  /* DMA controller clock enable */
  __HAL_RCC_DMA1_CLK_ENABLE();

  /* DMA interrupt init */
  /* DMA1_Channel1_IRQn interrupt configuration */
  HAL_NVIC_SetPriority(DMA1_Channel1_IRQn, 1, 0);
  HAL_NVIC_EnableIRQ(DMA1_Channel1_IRQn);
  /* DMA1_Channel7_IRQn interrupt configuration */
  HAL_NVIC_SetPriority(DMA1_Channel7_IRQn, 2, 0);
  HAL_NVIC_EnableIRQ(DMA1_Channel7_IRQn);

}

/**
  * @brief GPIO Initialization Function
  * @param None
  * @retval None
  */
static void MX_GPIO_Init(void)
{
  GPIO_InitTypeDef GPIO_InitStruct = {0};
  /* USER CODE BEGIN MX_GPIO_Init_1 */

  /* USER CODE END MX_GPIO_Init_1 */

  /* GPIO Ports Clock Enable */
  __HAL_RCC_GPIOC_CLK_ENABLE();
  __HAL_RCC_GPIOD_CLK_ENABLE();
  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(LD2_GPIO_Port, LD2_Pin, GPIO_PIN_RESET);

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(GPIOB, MARK_SMP_Pin|MARK_BLK_Pin, GPIO_PIN_RESET);

  /*Configure GPIO pin : B1_Pin */
  GPIO_InitStruct.Pin = B1_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_IT_FALLING;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(B1_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pin : LD2_Pin */
  GPIO_InitStruct.Pin = LD2_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(LD2_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pins : MARK_SMP_Pin MARK_BLK_Pin */
  GPIO_InitStruct.Pin = MARK_SMP_Pin|MARK_BLK_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;
  HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

  /* EXTI interrupt init*/
  HAL_NVIC_SetPriority(EXTI15_10_IRQn, 3, 0);
  HAL_NVIC_EnableIRQ(EXTI15_10_IRQn);

  /* USER CODE BEGIN MX_GPIO_Init_2 */
  /* PB0 (MARK_SMP), PB10 (MARK_BLK): GPIOB->CRL/CRH MODE = 11 (50MHz), CNF = 00 (push-pull)
   * PC13 (B1, 보드 풀업, 눌림 = Low): AFIO->EXTICR4.EXTI13 = 0010 (PC), EXTI->FTSR.TR13 = 1, IMR.MR13 = 1 */
  /* USER CODE END MX_GPIO_Init_2 */
}

/* USER CODE BEGIN 4 */
/* ------------------------------------------------------------------------- */
/* HAL 콜백 (ISR 아님: DMA1_Channel1_IRQHandler -> HAL_DMA_IRQHandler 가 호출)    */
/* ------------------------------------------------------------------------- */
/* TIM3 업데이트 = ADC 트리거 시점. 1ms 마다 PB0 토글 -> 500Hz 구형파 (엣지 간격 = 샘플링 주기 1ms)
 * TIM3_IRQHandler -> HAL_TIM_IRQHandler -> 이 콜백. 우선순위 0 으로 지터 최소화 */
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
  if (htim->Instance == TIM3) {
    MARK_SMP_GPIO_Port->ODR ^= MARK_SMP_Pin;
  }
}

/* B1(PC13) 눌림: AUTO <-> MANUAL. EXTI15_10_IRQHandler -> HAL_GPIO_EXTI_IRQHandler -> 이 콜백
 * 기계식 버튼 채터링을 시간 기준(200ms)으로 거른다 */
void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin)
{
  static uint32_t last;
  if (GPIO_Pin == B1_Pin) {
#ifdef SIM_HSI
    /* Proteus: 모델이 뗄 때(상승 엣지)에도 인터럽트를 내는지 확인하고, 눌린 상태(Low)일 때만 토글한다.
     * 실보드는 FTSR 만 켜져 있어 하강 엣지에서만 들어오므로 이 검사가 필요 없다 */
    sim_btn_irq++;
    if (HAL_GPIO_ReadPin(B1_GPIO_Port, B1_Pin) != GPIO_PIN_RESET) { sim_btn_skip_lvl++; return; }
#endif
    uint32_t now = HAL_GetTick();
    if (now - last < BTN_DEBOUNCE_MS) {
#ifdef SIM_HSI
      sim_btn_skip_deb++;
#endif
      return;
    }
    last = now;
    /* AUTO(0) <-> MANUAL(1). (mode == AUTO) ? MANUAL : AUTO 로 쓰면 GCC -Os 가 CLZ + LSR #5 로 만드는데,
     * Proteus CM3 모델에서 이 경로가 AUTO -> AUTO 로 계산되어 토글이 안 됐다 (디버깅 기록 건 P5). XOR 로 같은 동작 */
    mode = (ctrl_mode_t)((uint32_t)mode ^ 1U);
#ifdef SIM_HSI
    sim_mode_src = 'B';
#endif
    mode_changed = 1;
  }
}

/* DMA 가 마지막 바이트를 넘기고 USART TC 까지 끝남 (USART2_IRQHandler -> HAL_UART_IRQHandler -> 이 콜백) */
void HAL_UART_TxCpltCallback(UART_HandleTypeDef *huart)
{
  if (huart->Instance == USART2) tx_busy = 0;
}

/* 명령 1바이트 수신 -> main 에 넘기고 다음 바이트 수신을 다시 건다 */
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
  if (huart->Instance == USART2) {
    rx_cmd = (char)rx_byte;
    HAL_UART_Receive_IT(&huart2, &rx_byte, 1);
  }
}

/* 오버런(ORE)·프레이밍 오류 등: HAL 이 수신을 멈추므로 다시 건다 */
void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
  if (huart->Instance == USART2) {
    tx_busy = (huart->gState == HAL_UART_STATE_READY) ? 0 : tx_busy;
    HAL_UART_Receive_IT(&huart2, &rx_byte, 1);
  }
}

void HAL_ADC_ConvHalfCpltCallback(ADC_HandleTypeDef *hadc)   /* 앞 절반 완료 (DMA 는 뒤 절반에 쓰는 중) */
{
  if (hadc->Instance == ADC1) process_half(&adc_buf[0]);
}

void HAL_ADC_ConvCpltCallback(ADC_HandleTypeDef *hadc)       /* 뒤 절반 완료 (DMA 는 앞 절반으로 돌아감) */
{
  if (hadc->Instance == ADC1) process_half(&adc_buf[ADC_BUF_LEN / 2U]);
}
/* USER CODE END 4 */

/**
  * @brief  This function is executed in case of error occurrence.
  * @retval None
  */
void Error_Handler(void)
{
  /* USER CODE BEGIN Error_Handler_Debug */
  /* 클럭(HSE) 기동 실패 등 초기화 오류: 인터럽트를 끄고 멈춘다. 디버거로 호출 위치를 확인한다 */
  __disable_irq();
#ifdef SIM_HSI
  sim_diag_hex("\r\n[SIM] Error_Handler, called from ", (uint32_t)__builtin_return_address(0));
  sim_diag_puts("\r\n");
#endif
  while (1) {
  }
  /* USER CODE END Error_Handler_Debug */
}
#ifdef USE_FULL_ASSERT
/**
  * @brief  Reports the name of the source file and the source line number
  *         where the assert_param error has occurred.
  * @param  file: pointer to the source file name
  * @param  line: assert_param error line source number
  * @retval None
  */
void assert_failed(uint8_t *file, uint32_t line)
{
  /* USER CODE BEGIN 6 */
  /* User can add his own implementation to report the file name and line
     number, ex: printf("Wrong parameters value: file %s on line %d\r\n", file,
     line) */
  /* USER CODE END 6 */
}
#endif /* USE_FULL_ASSERT */
