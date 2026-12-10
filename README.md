# ADC-PWM-UART 제어기 (STM32F103RB)

**한 줄 요약:** 아날로그 입력을 1 kHz로 샘플링(TIM3 트리거 + DMA)해 20 kHz PWM 듀티로 바꾸고, PWM을 RC로 되읽어 확인하며, 결과를 USART2로 보내고 IWDG가 이 흐름 전체를 감시하는 Nucleo-F103RB 펌웨어.

## 스펙

| 구분 | 장치 | 핵심 설정 |
|---|---|---|
| 클럭 | RCC | HSE 바이패스 8 MHz × PLL 9 = SYSCLK 72 MHz, APB1 36 MHz, APB2 72 MHz |
| 필수 | ADC1 | **채널당 1 kHz, 2채널** (CH0 PA0 입력, CH1 PA1 되읽기). TIM3 TRGO 트리거(PSC 71, ARR 999), ADC 클럭 12 MHz, 55.5 cycles |
| 필수 | PWM (TIM1 CH1, PA8) | **20 kHz**: PSC 0, ARR 3599 → 72 MHz / 3600. CCR = D × 3600 / 100, 분해능 약 11.8 bit, BDTR.MOE = 1 |
| 필수 | USART2 (PA2/PA3) | **115200 bps, 8N1**, BRR 0x0138 (오차 +0.16 %), TX는 DMA, RX는 인터럽트 |
| 후보 ① | GPIO | PB0 샘플링 마커, PB10 블록 마커, PA5 LD2 상태, PC13 B1 모드 전환(EXTI) |
| 후보 ③ | DMA | DMA1 CH1: ADC 원형 버퍼 400 half-word(100 ms마다 HT/TC), DMA1 CH7: USART2 TX |
| 후보 ④ | IWDG | ÷32, RLR 624 → 0.5 s. 새 ADC 블록이 도착할 때만 리프레시 |

필수 3종 + 후보 3종(GPIO, DMA, IWDG), 보조로 TIM3를 쓴다. 계산 근거는 [docs/calculations.md](docs/calculations.md)에 있다.

## 동작 요약

```
AD2 W1 → PA0 ─┐                                    ┌→ TIM1 CH1 20 kHz → PA8 ─┬→ (부하/AD2)
              ├ ADC1 ← TIM3 1 kHz → DMA1 CH1 → 평균 ┤                        │
PA1 ← RC ─────┘        (PB0 마커)   (PB10 마커)      ├→ IWDG 리프레시          │
      ▲                                             └→ DMA1 CH7 → USART2 → PC│
      └──────────────────── 10 kΩ / 1 µF ─────────────────────────────────────┘
```

1. TIM3가 1 ms마다 ADC1을 트리거해 CH0(입력)과 CH1(PWM 되읽기)을 변환하고, DMA가 CPU 없이 원형 버퍼에 쌓는다.
2. 100 ms(100 샘플)마다 DMA 콜백이 평균·최소·최대를 계산한다.
3. **AUTO 모드**에서는 CH0 평균에 비례해 PWM 듀티가 바뀐다(0 V → 0 %, 1.65 V → 50 %, 3.3 V → 99.97 %: CCR 최대 3599, 텔레메트리 `duty=99.9`). **MANUAL 모드**에서는 PC에서 보낸 명령으로 듀티를 정한다.
4. PWM은 RC 필터를 거쳐 CH1로 돌아오고, 실제 평균 전압과 기대값(D × 3.3 V)의 차이를 `fb_err`로 보고한다.
5. 매 블록마다 텔레메트리 한 줄을 DMA로 USART2에 보낸다.
   `t=12.3,mode=A,ch0=1650,ch1=1648,min0=650,max0=2650,duty=50.0,ccr=1800,fb_err=-2` (mV, %)
6. IWDG는 새 블록이 도착할 때만 리프레시된다. 타이머, ADC, DMA, 메인 루프 중 하나라도 멈추면 0.5 s 뒤 리셋되고, 부팅 메시지에 `reset cause: IWDG`가 찍힌다.

| 입력 | 결과 |
|---|---|
| PA0 전압을 올림 (AUTO) | PA8 듀티 증가, PA1 전압 증가, 텔레메트리 `duty` 증가 |
| B1 버튼 | AUTO ↔ MANUAL 전환 (LD2: AUTO 1 Hz, MANUAL 4 Hz 점멸) |
| 터미널 `a` / `m` | AUTO / MANUAL |
| 터미널 `0`~`9` | MANUAL로 바꾸고 듀티 0~90 % |
| 터미널 `+` / `-` | MANUAL 듀티 ±10 % |
| 터미널 `s` / `?` | 상태 / 도움말 |
| 터미널 `w` | IWDG 시험: 리프레시 중단 → 약 0.5 s 뒤 리셋 (LD2 켜짐, PB10 High 고정) |

## 시연 동영상

- YouTube: https://youtu.be/xL4EAeI4t-A
- 공개 방식: 비공개 + sckim@hknu.kr 공유

## 저장소 구성

| 경로 | 내용 |
|---|---|
| `firmware/` | CubeMX `AdcPwmUart.ioc`, PlatformIO 프로젝트, 소스(`Core/`). 사용자 코드는 모두 `USER CODE BEGIN/END` 안에 있다 |
| `proteus/` | Proteus 프로젝트(STM32F103C8) |
| `schematic/` | 회로도와 배선표 |
| `docs/` | 설계, 계산 시트, 디버깅 기록, Proteus·AD2 가이드, 캡처(`docs/img/`) |

## 빌드

VS Code + PlatformIO에서 `firmware/`를 연다. 빌드 환경은 두 개다.

| 환경 | 용도 | 클럭 | 결과물 |
|---|---|---|---|
| `nucleo_f103rb` | 실보드 Build / Upload | HSE 바이패스 × 9 = 72 MHz | `firmware/.pio/build/nucleo_f103rb/firmware.elf` |
| `proteus` (`-DSIM_HSI`) | Proteus 시뮬레이션 | HSI / 2 × 16 = 64 MHz (회로에 외부 클럭 없음) | `firmware/.pio/build/proteus/firmware.elf` |

두 빌드 모두 PWM 20 kHz, ADC 트리거 1 kHz, UART 115200 bps로 같다. Proteus 빌드에서 다른 점은 [docs/proteus_guide.md](docs/proteus_guide.md) 1절에 있다. `proteus/AdcPwmUart.pdsprj`의 Program File은 상대경로 `..\firmware\.pio\build\proteus\firmware.elf`라서, 저장소를 어디에 받아도 `proteus` 빌드 후 바로 열 수 있다. PlatformIO가 없으면 GitHub Actions의 `firmware` 실행 결과 Artifacts(`firmware-proteus`)에서 ELF를 받아 같은 경로에 둔다.

CubeMX로 다시 생성할 때는 `AdcPwmUart.ioc`를 열고 Generate한다. 사용자 코드와 Proteus용 설정은 모두 `USER CODE` 블록 안에 있어 재생성 후에도 남는다(CI가 블록 밖 수정 여부를 검사한다).

## 알려진 한계

- 최대 듀티(CCR 3599 = 99.97 %)의 Low 펄스는 약 14 ns라 AD2(샘플 간격 10 ns)로는 측정할 수 없다. 터미널 값으로만 확인한다.
- A0(PA0)에 입력을 연결하지 않거나 점퍼가 헐거우면 핀이 떠서 `ch0`이 약 1.7 V(≈1737 mV) 근처에 머문다. AUTO 모드 시험 전 `ch0`이 입력을 따라가는지 먼저 확인한다(디버깅 기록 건 6).
- RC 되읽기 필터(10 kΩ, 1 µF)는 실보드에서 연결하지 못해 `fb_err` 검증은 미완료다. RC가 없으면 PA1이 떠서 `ch1`·`fb_err` 값은 의미가 없다(디버깅 기록 건 2).
- USART2(PA2/PA3)는 ST-LINK 가상 COM 포트에 연결되어 있고 Arduino D0/D1에는 기본 상태로 연결되어 있지 않다. AD2로 볼 때는 CN10-35(PA2) 또는 CN3 RX 핀을 쓴다.

## 시뮬레이션과 실보드

- Proteus에는 F103RB 모델이 없어 같은 medium-density인 STM32F103C8을 쓴다. 모든 신호가 PA/PB/PC13이라 C8에서도 핀이 빠지지 않는다. 차이는 [docs/design.md](docs/design.md) 5절 표에 있다.
- 실보드 측정은 Analog Discovery 2로 한다. [docs/ad2_guide.md](docs/ad2_guide.md)
