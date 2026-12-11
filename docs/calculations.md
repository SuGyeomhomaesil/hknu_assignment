# 계산 시트

모든 계산은 **식 → 대입 → 결과 → 사용한 레지스터/설정값** 순서로 쓴다. 클럭 기준은 과제 4절과 같다(SYSCLK 72 MHz, APB2 72 MHz, APB1 36 MHz). 실측값은 8절 비교표에 있다(Proteus·AD2 측정 완료).

## 1. 시스템 클럭

| 단계 | 내용 |
|---|---|
| 식 | SYSCLK = f_HSE × PLLMUL, HCLK = SYSCLK / AHBPRE, PCLK1 = HCLK / PPRE1, PCLK2 = HCLK / PPRE2 |
| 대입 | 8 MHz × 9, 72 / 1, 72 / 2, 72 / 1 |
| 결과 | SYSCLK = HCLK = 72 MHz, PCLK1 = 36 MHz, PCLK2 = 72 MHz. APB1 분주가 1이 아니므로 APB1 타이머 클럭 = 36 × 2 = 72 MHz |
| 설정 | RCC_CR.HSEBYP = 1, HSEON = 1 / RCC_CFGR.PLLSRC = 1(HSE), PLLXTPRE = 0, PLLMUL = 0111(×9), HPRE = 0000, PPRE1 = 100(÷2), PPRE2 = 000(÷1), SW = 10(PLL) / FLASH_ACR.LATENCY = 010(2 WS, 48 < SYSCLK ≤ 72 MHz) |
| 근거 | Nucleo-F103RB는 ST-LINK의 MCO 8 MHz가 OSC_IN(PD0)에 들어오므로 크리스털이 아닌 **바이패스** 모드를 쓴다. 교수님 예제(HSI/2 × 16 = 64 MHz)와 달리 과제 기준 72 MHz에 맞췄다. 확인: 부팅 메시지 `SYSCLK=72000000` |

## 2. ADC 클럭과 변환 시간

| 단계 | 내용 |
|---|---|
| 식 | f_ADC = PCLK2 / ADCPRE (≤ 14 MHz), T_conv = (T_SMP + 12.5) / f_ADC |
| 대입 | 72 MHz / 6, (55.5 + 12.5) / 12 MHz |
| 결과 | f_ADC = 12 MHz, T_conv = 5.67 µs/채널, 2채널 스캔 = 11.3 µs (샘플 주기 1 ms의 1.1 %) |
| 설정 | RCC_CFGR.ADCPRE = 10(÷6) / ADC1_SMPR2.SMP0 = SMP1 = 101(55.5 cycles) / ADC1_CR1.SCAN = 1 / ADC1_CR2.CONT = 0, EXTSEL = 100(TIM3_TRGO), EXTTRIG = 1, DMA = 1 / ADC1_SQR1.L = 0001(2변환), SQR3.SQ1 = 0(CH0), SQ2 = 1(CH1) |
| 근거 | ÷4이면 18 MHz로 상한(14 MHz)을 넘는다. 55.5 cycles는 RC 되읽기(10 kΩ) 입력에도 충분하다: R_AIN(max) = T_s / (f_ADC × C_ADC × ln 2^14) − R_ADC = 55.5 / (12 MHz × 8 pF × 9.70) − 1 kΩ ≈ 58 kΩ |

분해능: LSB = 3.3 V / 4096 = 0.806 mV.

## 3. 샘플링 1 kHz (TIM3 TRGO)

| 단계 | 내용 |
|---|---|
| 식 | f_s = f_TIM3 / ((PSC + 1)(ARR + 1)) |
| 대입 | 72 MHz / ((71 + 1)(999 + 1)) = 72 MHz / 72 000 |
| 결과 | f_s = 1 kHz, T_s = 1 ms. 트리거 1회에 CH0·CH1을 스캔하므로 **채널당 1 kHz, 2채널** |
| 설정 | TIM3_PSC = 71, TIM3_ARR = 999, TIM3_CR2.MMS = 010(Update → TRGO), TIM3_DIER.UIE = 1(마커 인터럽트) |
| 검증 | 샘플마다 PB0 토글 → 500 Hz 구형파(주기 2 ms, 엣지 간격 1 ms) |

## 4. PWM 20 kHz (TIM1 CH1)

| 단계 | 내용 |
|---|---|
| 식 | f_PWM = f_TIM1 / ((PSC + 1)(ARR + 1)), CCR = D × (ARR + 1) / 100 |
| 대입 | 72 MHz / ((0 + 1)(3599 + 1)) = 72 MHz / 3600 |
| 결과 | f_PWM = 20 kHz (주기 50 µs). 듀티 분해능 1/3600 (log₂ 3600 ≈ 11.8 bit, 13.9 ns 단위) |
| 설정 | TIM1_PSC = 0, TIM1_ARR = 3599, TIM1_CR1.ARPE = 1, TIM1_CCMR1.OC1M = 110(PWM 1), OC1PE = 1, TIM1_CCER.CC1E = 1, CC1P = 0, **TIM1_BDTR.MOE = 1** |

듀티별 CCR (MANUAL 모드 숫자 명령):

| 명령 | 듀티 D | CCR = D × 3600 / 100 | High 폭 = CCR / 72 MHz | RC 평균 기대값 D × 3.3 V |
|---|---|---|---|---|
| `2` | 20 % | 720 | 10.0 µs | 0.66 V |
| `5` | 50 % | 1800 | 25.0 µs | 1.65 V |
| `8` | 80 % | 2880 | 40.0 µs | 2.64 V |

AUTO 모드 사상: CCR = avg_CH0 × 3600 / 4096 (0 → 0, 2048 → 1800, 4095 → 3599).

## 5. DMA 버퍼와 처리 주기

| 단계 | 내용 |
|---|---|
| 식 | N = 채널 수 × 반버퍼당 스캔 수 × 2, T_cb = 반버퍼당 스캔 수 / f_s |
| 대입 | 2 × 100 × 2, 100 / 1 kHz |
| 결과 | N = 400 half-word (800 B), HT·TC 콜백이 번갈아 100 ms마다 → 제어·텔레메트리·IWDG 리프레시 주기 100 ms |
| 설정 | DMA1_Channel1: CPAR = &ADC1->DR, CNDTR = 400, CCR.DIR = 0, MINC = 1, PSIZE = MSIZE = 01(16 bit), CIRC = 1, PL = 10(High), HTIE = TCIE = 1 |
| UART TX | DMA1_Channel7(USART2_TX 고정 배정): DIR = 1, MINC = 1, PSIZE = MSIZE = 00(8 bit), CIRC = 0, PL = 00(Low) / USART2_CR3.DMAT = 1 |
| 검증 | PB10이 블록마다 토글 → 5 Hz 구형파(엣지 간격 100 ms) |

## 6. UART 115200 bps 8N1

| 단계 | 내용 |
|---|---|
| 식 | USARTDIV = PCLK1 / (16 × baud), BRR = (DIV_Mantissa << 4) \| DIV_Fraction |
| 대입 | 36 000 000 / (16 × 115 200) = 19.531 → Mantissa = 19, Fraction = 0.531 × 16 = 8.5 → 8 |
| 결과 | BRR = 0x0138 (USARTDIV = 19.5), 실제 보율 = 36 MHz / (16 × 19.5) = 115 385 bps, 오차 +0.16 % |
| 설정 | USART2_BRR = 0x0138, CR1.M = 0(8 bit), PCE = 0(No parity), TE = RE = 1, RXNEIE = 1 / CR2.STOP = 00(1 stop) / CR3.DMAT = 1 |
| 부하 | 1문자 = 10 bit = 86.8 µs, 텔레메트리 약 90자 = 7.8 ms / 100 ms ≈ 8 % |

HAL 계산(UART_BRR_SAMPLING16): DIV = 25 × 36 000 000 / (4 × 115 200) = 1953 → Mantissa 19, Fraction ((1953 − 1900) × 16 + 50) / 100 = 8 → 0x138. 손 계산과 같다.

## 7. IWDG 타임아웃

| 단계 | 내용 |
|---|---|
| 식 | t_out = 4 × 2^PR × (RLR + 1) / f_LSI |
| 대입 | 4 × 2³ × (624 + 1) / 40 kHz = 32 × 625 / 40 000 |
| 결과 | 0.5 s (f_LSI 30~60 kHz 편차 → 0.33~0.67 s). 리프레시 100 ms는 최소값 0.33 s의 1/3 이하 |
| 설정 | IWDG_KR = 0xCCCC(시작), 0x5555(쓰기 허용), IWDG_PR = 011(÷32), IWDG_RLR = 624, 리프레시 IWDG_KR = 0xAAAA / DBGMCU_CR.DBG_IWDG_STOP = 1 |
| 검증 | `w` 명령 → 마지막 리프레시(`w` 직전 마지막 PB10 블록 토글)부터 PB0 마커가 끊길 때까지를 AD2로 측정. `w` 이후에는 PB10이 High로 고정되므로, 그 상승 엣지는 시험 시작 시점이지 마지막 리프레시가 아니다 → f_LSI 역산: f_LSI = 32 × 625 / t_측정 |

## 8. RC 되읽기 필터 (PA8 → PA1)

| 단계 | 내용 |
|---|---|
| 식 | f_c = 1 / (2πRC), τ = RC, V_ripple,pp ≈ V_DD × D(1 − D) / (f_PWM × RC) |
| 대입 | R = 10 kΩ, C = 1 µF → 1 / (2π × 0.01 s), 3.3 × 0.25 / (20 000 × 0.01) |
| 결과 | f_c = 15.9 Hz, τ = 10 ms(5τ = 50 ms 안에 정착), D = 50 %에서 리플 ≈ 4 mV(5 LSB) |
| 기대값 | V_CH1 ≈ D × 3.3 V. 텔레메트리 `fb_err` = ch1 − D × 3300 (mV) |

## 9. 계산 vs 측정 비교표

| 항목 | 계산값 | Proteus | 실보드(AD2) | 오차·비고 |
|---|---|---|---|---|
| SYSCLK | 72 MHz | 64 000 000 Hz (Proteus 빌드 HSI/2 × 16, 부팅 메시지) | 72 000 000 Hz (부팅 메시지, `rb_term_boot.png`) | 0 % |
| PWM 주파수 | 20.000 kHz | 주기 50 µs = 20 kHz (스코프 A=PA8, 20 µs/div에서 2.5 div, 눈금 판독, `sim_pwm_20khz.png`). 부팅 메시지 `20000 Hz, ARR=3199` | 20.000 kHz (`rb_ad2_pwm_d20/d50/d80.png`) | 0 % |
| PWM 듀티 20/50/80 % High 폭 | 10.0 / 25.0 / 40.0 µs | 반전되어 나옴: 텔레메트리 44.9 %일 때 PA8 High 약 55 %(`sim_pwm_20khz.png`, 눈금 판독). 모델 한계(건 P4) | 9.9992 / 24.999 / 39.998 µs (PosDuty 19.999 / 49.998 / 79.996 %) | < 0.01 % |
| PWM 최대 듀티 (CCR 3599) | 99.97 %, Low 폭 13.9 ns | | 측정 불가: 13.9 ns는 AD2 스코프 샘플 간격(100 MS/s, 10 ns)의 약 1.4배에 불과하고 대역폭(약 30 MHz)에 따른 상승 시간도 비슷한 크기라 신뢰성 있게 분해하기 어려움. 터미널 `duty=99.9`, `ccr=3599`로 확인(`rb_term_3v3.png`) | 사유 기재 |
| 샘플링 주기 (PB0 엣지 간격) | 1.000 ms | 1 ms (스코프 B=PB0, 1 ms/div에서 주기 2 div = 2 ms, 엣지 간격 1 div, 눈금 판독, `sim_sampling_marker.png`) | 1.003 ms (커서 ΔX, 1 MHz 샘플링 → 분해능 1 µs, `rb_ad2_sampling.png`) | +0.3 % (커서 위치 오차 포함) |
| 블록 주기 (PB10 엣지 간격) | 100 ms | | 100.8 ms (커서 ΔX, 2 kHz 샘플링 → 분해능 0.5 ms, `rb_ad2_block.png`) | +0.8 % (커서 위치 오차 포함) |
| UART 비트 폭 | 8.67 µs (1/115 385) | | 8.68 µs (10문자 ΔX 867.9 µs ÷ 100 bit, `rb_ad2_uart.png`) | +0.1 % |
| IWDG 타임아웃 | 0.5 s (0.33~0.67) | 리셋은 발생. 1차 약 1.4 s(리프레시 중단 23.573 s → 마지막 텔레메트리 24.9 s 뒤), 2차(시연 영상) 약 0.9 s(중단 6.108 s 뒤). 실행마다 0.9~1.4 s로 흔들림. 리셋 원인 `POWER-ON (CSR=0x0C000000)` → 모델 한계(디버깅 기록 건 P3) | 약 0.50 s: `w` 시점(PB10 High 고정 상승 엣지) → PB0 정지 커서 ΔX 492.6 ms + 그 전 마지막 리프레시(하강 엣지)까지 약 11 ms(화면 판독, ±2 ms). Logic Record 50 k 샘플 @ 10 kHz, `rb_ad2_iwdg.png`. 부팅 메시지 `reset cause: IWDG (CSR=0x24000000)` | 약 +1 % 이내(근사), 허용 범위 안. 역산 f_LSI ≈ 32 × 625 / 0.504 s ≈ 39.7 kHz |
| AD2 자체 점검 (W1 → C1/C2 직결) | 2.65 / 0.65 V | | C1 2.652 / 0.648 V, C2 2.653 / 0.647 V (12/09) | ±3 mV, 오프셋 없음 |
| 입력 사인 (W1 → A0, 2 Hz) | 0.65~2.65 V | | 12/09: 0.677~2.682 V (C2, `rb_ad2_input_sine.png`). 12/07: 0.736~2.739 V, 보드 `min0`/`max0` ≈ 717~736 / 2735 mV | 12/09 약 +30 mV, 12/07 약 +90 mV |
| AUTO 추종 high (W1 DC 2.5 V) | 듀티 75.8 % (2500/3300), CCR 2727 | | C2 ≈ 2.5 V, 터미널 `ch0 = 2523`, `duty = 76.4`, `ccr = 2751`, C1 PosDuty 76.423 % (`rb_ad2_pwm_follow_hi.png`) | +0.7 %p. 실제 입력이 2.523 V로 +23 mV 높음(W1·ADC 오차). `ch0` 기준 기대 듀티 76.45 %, CCR 2752와는 일치 |
| AUTO 추종 low (W1 DC 0.8 V) | 듀티 24.2 % (800/3300), CCR 873 | | 터미널 `ch0 = 826`, `duty = 25.0`, `ccr = 900~901`, C1 PosDuty 25.004 % (`rb_ad2_pwm_follow_lo.png`) | +0.8 %p. 실제 입력이 0.826 V로 +26 mV 높음. `ch0` 기준 기대 듀티 25.03 %와 일치 |
| MANUAL `2`/`5`/`8` CCR | 720 / 1800 / 2880 | | 터미널 `ccr = 720 / 1800 / 2880` (20 / 50 / 80 %), 12/09 | 0 % |
| RC 평균 (D = 50 %) | 1.65 V | `ch1` = 1644 mV, `fb_err` = −6 mV (10 kΩ·1 µF, MANUAL 50 %). 20 %: 2636 mV, 60 %: 1314 mV → (1 − D) × 3.3 V(2640 / 1320 mV)와 6 mV 이내로 일치. Proteus TIM1 출력이 반전되어 나오기 때문(디버깅 기록 건 P4) | 측정 못 함: 실습실에 10 kΩ·1 µF 부품이 없어 RC 미연결. PA1이 떠서 `ch1` 1174~1982 mV, `fb_err` ±540~840 mV | 미완료 (디버깅 기록 건 2) |

비고 (Proteus): Proteus는 외부 클럭이 없어 `env:proteus` 빌드(SYSCLK 64 MHz, TIM1 ARR 3199, TIM3 PSC 63)로 실행한다. 부팅 메시지의 `ADC: TIM3 TRGO 1000 Hz`도 설정값에서 계산한 값이다. Proteus 스코프 값은 커서 없이 눈금으로 읽어 분해능이 약 0.2 div(PWM 4 µs, 마커 0.2 ms)다. 빈 Proteus 칸은 시뮬레이션에서 측정하지 않은 항목이다. IWDG는 시뮬레이션에서 리셋 동작만 확인하고, 시간과 리셋 원인은 실보드 값을 기준으로 한다.

비고 (12/09 AUTO 추종): C1 Maximum이 2.75 V로 나온 것은 C1 범위를 500 mV/div로 둬서 3.3 V High 레벨이 측정 범위 밖으로 잘렸기 때문으로 보인다(12/07 1 V/div 캡처에서는 0~3.3 V). PosDuty는 중간 레벨에서 판정하므로 영향을 받지 않는다. PWM 주파수는 두 캡처 모두 주기 50 µs(20 kHz)로 보인다.
