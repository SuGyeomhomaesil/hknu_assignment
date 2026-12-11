# Proteus 시뮬레이션 가이드 (STM32F103C8)

## 1. 펌웨어 빌드

1. VS Code + PlatformIO에서 `firmware/` 폴더를 연다.
2. PlatformIO 사이드바(개미 아이콘) → **Project Tasks → proteus → Build**를 누른다. 터미널에서는 `pio run -e proteus`.
3. `firmware/.pio/build/proteus/firmware.elf`가 생긴다. **이 ELF를 Proteus에 넣는다.** 실보드용(`.pio/build/nucleo_f103rb/firmware.elf`)을 넣으면 안 된다.

### 코드 위치 (CubeMX 재생성 대비)

| 내용 | 위치 |
|---|---|
| HSI 64 MHz 클럭 설정 `SystemClock_Config_Sim()`, `[SIM]` 출력 함수 | `firmware/Core/Src/sim_proteus.c` (사용자 파일, CubeMX가 건드리지 않음) |
| 클럭 함수 호출 (실보드 `SystemClock_Config()` / Proteus `SystemClock_Config_Sim()`) | `main.c` `USER CODE Init` 블록. `.ioc`에서 SystemClock_Config 호출 자동 생성을 껐다(Project Manager → Advanced Settings → Do Not Generate Function Call) |
| TIM1 ARR 3199·CCR, TIM3 PSC 63 재설정 | `main.c` `USER CODE TIM1_Init 2`, `TIM3_Init 2` 블록 (`#ifdef SIM_HSI`) |
| CubeMX 값(ARR 3599, PSC 71)과 계산 매크로 일치 검사 | `main.c` `USER CODE PD`의 `_Static_assert` (실보드 빌드) |

CubeMX가 만드는 부분(`MX_TIMx_Init`, `SystemClock_Config`)은 `.ioc` 값 그대로(72 MHz 기준) 두었다. GitHub Actions가 두 빌드를 하고, `firmware/tools/check_user_code.py`로 사용자 식별자가 `USER CODE` 블록 밖에 없는지 검사한다.

### 왜 Proteus용 빌드가 따로 있나

실보드는 HSE **바이패스**로 기동한다. Nucleo의 ST-LINK가 8 MHz 클럭(MCO)을 OSCIN에 넣어 주기 때문이다. Proteus 회로에는 이 클럭이 없어서 `HAL_RCC_OscConfig`가 HSE 준비를 기다리다 실패하고 `Error_Handler`에서 멈춘다(터미널 무출력, 모든 핀 평탄). OSCIN에 8 MHz DCLOCK을 달면 기동은 되지만 시뮬레이션이 실시간보다 크게 느려진다(CPU 부하 경고).

그래서 `env:proteus`는 빌드 플래그 `-DSIM_HSI`로 교수님 예제처럼 **내부 HSI**를 쓴다.

| | 실보드 `nucleo_f103rb` | Proteus `proteus` |
|---|---|---|
| 클럭원 | HSE 8 MHz 바이패스 × 9 | HSI 8 MHz / 2 × 16 |
| SYSCLK | 72 MHz | 64 MHz (HSI로 낼 수 있는 최대) |
| APB1 / APB2 | 36 / 72 MHz | 32 / 64 MHz |
| TIM1 (PWM) | PSC 0, ARR 3599 → 20 kHz | PSC 0, ARR 3199 → 20 kHz |
| TIM3 (ADC 트리거) | PSC 71, ARR 999 → 1 kHz | PSC 63, ARR 999 → 1 kHz |
| ADC 클럭 (/6) | 12 MHz | 10.67 MHz (상한 14 MHz 이내) |
| USART2 | 115200 bps (HAL이 PCLK1로 BRR 계산) | 115200 bps |
| IWDG | LSI, 0.5 s | 같음 |

Proteus 빌드는 이 밖에 두 가지가 다르다. ① DBGMCU 레지스터 쓰기(`__HAL_DBGMCU_FREEZE_IWDG`)를 하지 않는다. Proteus 모델에서 이 쓰기 때문에 부팅 전에 멈췄다(`debug_log.md` 건 P2). ② 부팅 중 단계마다 터미널에 `[SIM] reset …`, `[SIM] init TIM1` 같은 줄을 찍는다. 시뮬레이션이 멈추면 **마지막 `[SIM]` 줄**이 멈춘 위치다. `Error_Handler`나 `HardFault` 줄이 나오면 그 내용도 같이 기록한다.

PWM 듀티 분해능만 1/3600에서 1/3200으로 바뀌고, 기능과 주기는 같다. F103RB와 C8은 같은 medium-density라 레지스터·벡터·DMA 배정이 같고, 펌웨어 약 18 KB라 C8의 64 KB Flash에 들어간다.

## 2. 회로 만들기

교수님 예제 `Examples/03_ADC/04_ADC_DMA_TimTrigger/STM32F103R_ArduinoPinmap.pdsprj`를 **zip에서 새로 풀어** `proteus/proteus.pdsprj`로 복사해 시작하면 MCU(C8)와 전원 설정이 이미 되어 있다. 처음부터 만든다면 부품 `STM32F103C8`을 놓는다.

| 부품 (Proteus 이름) | 연결 | 설정 |
|---|---|---|
| STM32F103C8 | - | Program File = `.pio/build/proteus/firmware.elf`. **나머지 속성은 원본 그대로 둔다**(OSC Frequency 0, Clock Scale 8 Times). OSCIN/OSCOUT에는 아무것도 달지 않는다(DCLOCK 불필요) |
| VIRTUAL TERMINAL | RXD ← PA2, TXD → PA3 | 115200, 8 data, No parity, 1 stop |
| OSCILLOSCOPE | A: PA8 (PWM), B: PB0 (샘플링 마커), C: PB10 (블록 마커), D: PA1 (RC) | - |
| SIGNAL GENERATOR (또는 VSINE) | + → PA0, − → GND | 사인 2 Hz, 오프셋 1.65 V, 진폭 1 V (최대 0.65~2.65 V) |
| POT-HG (대안) | 양끝 3.3 V / GND, 가운데 → PA0 | 손으로 돌려 듀티 변화를 보여 줄 때 |
| RES 10k + CAP 1uF | PA8 ─ 10 kΩ ─┬─ PA1, 1 µF ─ GND | RC 되읽기 |
| LED-GREEN + RES 330 | PA5 ─ 330 Ω ─ LED ─ GND | LD2 대용 |
| BUTTON + RES 10k | PC13 ─ 버튼 ─ GND, PC13 ─ 10 kΩ ─ 3.3 V | B1 대용 (보드처럼 풀업, 누르면 Low) |

## 3. 확인할 화면 (캡처해서 `docs/img/`에 저장)

| 캡처 | 기대값 | 파일 이름 예 |
|---|---|---|
| 가상 터미널 부팅 메시지 | `SYSCLK=64000000`(Proteus 빌드), `PWM: ... ARR=3199`, `20000 Hz`, `ADC: TIM3 TRGO 1000 Hz` | `sim_terminal_boot.png` |
| 가상 터미널 텔레메트리 | 100 ms마다 `t=..,mode=A,ch0=..` 한 줄 | `sim_terminal_telemetry.png` |
| 오실로스코프 A (PA8) | 주기 50 µs(20 kHz), 듀티가 ch0에 따라 변함 | `sim_pwm_20khz.png` |
| 오실로스코프 B (PB0) | 주기 2 ms 구형파 (엣지 간격 1 ms) | `sim_sampling_marker.png` |
| 터미널에 `w` 입력 | 다시 부팅되면 성공. **Proteus에서는 약 1.4 s 뒤 리셋되고 리셋 원인이 `POWER-ON`으로 나온다**(모델 한계, `debug_log.md` 건 P3). 시간과 원인은 실보드 값(약 0.50 s, `IWDG`, `debug_log.md` 건 8)을 기준으로 쓴다 | `sim_iwdg_reset.png` |

오실로스코프 시간축: PWM은 20 µs/div, 마커는 1 ms/div 정도가 보기 좋다.

## 4. 시뮬레이션이 안 되면

| 증상 | 확인할 것 | 보고서에 쓸 사유 예 |
|---|---|---|
| 터미널에 아무것도 안 나옴, MCU가 멈춤 | Program File이 `proteus` 빌드 ELF인지(실보드 ELF는 HSE 바이패스라 여기서 멈춘다, `debug_log.md` 건 P1). 부팅 메시지의 SYSCLK가 64000000인지 | "시뮬레이션 회로에 외부 클럭이 없어 HSI 64 MHz 빌드를 따로 썼다" |
| 시뮬레이션이 매우 느림 (실시간 대비 %가 낮음) | RC 필터(아날로그 해석)와 20 kHz PWM이 같이 있으면 느려질 수 있다. RC를 빼고 PA1에 가변저항을 달아 비교 | "시뮬레이션 속도 한계": RC 되읽기는 실보드에서 측정 |
| 버튼이 여러 번 눌린 것처럼 동작 | 펌웨어 디바운스(200 ms)가 있으므로 보통 문제 없음 | - |

시뮬레이션이 안 되는 항목은 **무엇을, 왜**를 보고서 6장과 영상에서 설명한다("어려워서"는 사유가 아님).

## 5. 저장소에 올리기 전

- `.pdsprj`를 `proteus/`에 저장한다. 백업 파일(`*.pdsbak`), `Last Loaded` 파일은 `.gitignore`가 거른다.
- Program File 경로가 `C:\Users\<이름>\...` 같은 절대경로면 **상대경로**(`..\firmware\.pio\build\proteus\firmware.elf`)로 바꾼다.
- 회로도 이미지(File → Export Graphics, PNG)를 `schematic/`에 저장한다.
