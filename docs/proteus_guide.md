# Proteus 시뮬레이션 가이드 (STM32F103C8)

## 1. 펌웨어 빌드

1. VS Code + PlatformIO에서 `firmware/` 폴더를 연다.
2. Build(✓)를 누르면 `firmware/.pio/build/nucleo_f103rb/firmware.elf`가 생긴다. 실보드용과 **같은 ELF**를 Proteus에 넣는다(F103RB와 C8은 같은 medium-density라 레지스터·벡터·DMA 배정이 같고, 펌웨어 약 18 KB라 C8의 64 KB Flash에 들어간다).

## 2. 회로 만들기

교수님 예제 `Examples/03_ADC/04_ADC_DMA_TimTrigger/STM32F103R_ArduinoPinmap.pdsprj`를 `proteus/AdcPwmUart.pdsprj`로 복사해 시작하면 MCU(C8)와 전원 설정이 이미 되어 있다. 처음부터 만든다면 부품 `STM32F103C8`을 놓는다.

| 부품 (Proteus 이름) | 연결 | 설정 |
|---|---|---|
| STM32F103C8 | - | Program File = 위 ELF, Crystal/Clock Frequency = 8 MHz |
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
| 가상 터미널 부팅 메시지 | `SYSCLK=72000000`, `PWM: ... 20000 Hz`, `ADC: TIM3 TRGO 1000 Hz` | `sim_terminal_boot.png` |
| 가상 터미널 텔레메트리 | 100 ms마다 `t=..,mode=A,ch0=..` 한 줄 | `sim_terminal_telemetry.png` |
| 오실로스코프 A (PA8) | 주기 50 µs(20 kHz), 듀티가 ch0에 따라 변함 | `sim_pwm_20khz.png` |
| 오실로스코프 B (PB0) | 주기 2 ms 구형파 (엣지 간격 1 ms) | `sim_sampling_marker.png` |
| 터미널에 `w` 입력 | 약 0.5 s 뒤 `reset cause: IWDG` | `sim_iwdg_reset.png` |

오실로스코프 시간축: PWM은 20 µs/div, 마커는 1 ms/div 정도가 보기 좋다.

## 4. 시뮬레이션이 안 되면

| 증상 | 확인할 것 | 보고서에 쓸 사유 예 |
|---|---|---|
| 터미널에 아무것도 안 나옴, MCU가 멈춤 | HSE 바이패스 기동 실패로 `Error_Handler`에 들어갔는지(디버그 창에서 PC 확인). MCU 클럭 속성이 8 MHz인지 | 모델이 HSE 바이패스를 지원하지 않으면 "모델 미지원"으로 기록하고 실보드로 보인다 |
| 시뮬레이션이 매우 느림 (실시간 대비 %가 낮음) | RC 필터(아날로그 해석)와 20 kHz PWM이 같이 있으면 느려질 수 있다. RC를 빼고 PA1에 가변저항을 달아 비교 | "시뮬레이션 속도 한계": RC 되읽기는 실보드에서 측정 |
| 버튼이 여러 번 눌린 것처럼 동작 | 펌웨어 디바운스(200 ms)가 있으므로 보통 문제 없음 | - |

시뮬레이션이 안 되는 항목은 **무엇을, 왜**를 보고서 6장과 영상에서 설명한다("어려워서"는 사유가 아님).

## 5. 저장소에 올리기 전

- `.pdsprj`를 `proteus/`에 저장한다. 백업 파일(`*.pdsbak`), `Last Loaded` 파일은 `.gitignore`가 거른다.
- Program File 경로가 `C:\Users\<이름>\...` 같은 절대경로면 **상대경로**(`..\firmware\.pio\build\nucleo_f103rb\firmware.elf`)로 바꾼다.
- 회로도 이미지(File → Export Graphics, PNG)를 `schematic/`에 저장한다.
