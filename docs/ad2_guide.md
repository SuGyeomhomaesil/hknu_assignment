# 실보드 측정 가이드 (Nucleo-F103RB + Analog Discovery 2)

## 0. 연결 전 안전 확인

1. **AD2 GND(검정 ↓ 핀)를 Nucleo GND(CN6 GND 또는 CN10-9)에 먼저 연결한다.**
2. WaveForms Wavegen에서 W1을 먼저 설정하고 스코프로 W1을 직접 재서 0~3.3 V 안에 있는지 확인한 뒤 PA0에 연결한다: Sine, 2 Hz, **Offset 1.65 V, Amplitude 1 V** (최대 2.65 V, 최소 0.65 V). 진폭은 1.65 V를 넘기지 않는다.
3. 캡처에 바탕화면, 계정 이름, 파일 경로가 보이지 않게 WaveForms 창만 캡처한다(Windows: Alt + PrtScn).

## 1. 배선표

| AD2 핀 | Nucleo 핀 | 신호 |
|---|---|---|
| W1 | A0 (PA0, CN8-1) | ADC 입력 |
| 1+ (스코프 C1) | D7 (PA8, CN9-8) | PWM |
| 2+ (스코프 C2) | A1 (PA1, CN8-2) | RC 되읽기 전압 |
| 1−, 2− | GND | 스코프 기준 |
| DIO 0 | A3 (PB0, CN8-4) | 샘플링 마커 |
| DIO 1 | CN10-35 (PA2) 또는 CN3 RX | UART TX (VCP와 같은 선을 병렬로 본다). **Arduino D1(TX)에는 PA2가 연결되어 있지 않다**(SB62/SB63 기본 개방, 디버깅 기록 건 4) |
| DIO 2 | D6 (PB10, CN9-7) | 블록 마커 |
| DIO 3 | CN10-11 (PA5) | LD2 |
| ↓ (GND) | GND | 공통 GND |

블록 마커(PB10, DIO2)는 Logic 10 kHz 이하, 200 ms/div로 보면 엣지 간격 100 ms가 보인다(`rb_ad2_block.png`).

RC 필터: D7(PA8) ─ 10 kΩ ─┬─ A1(PA1), 1 µF ─ GND.

PC 터미널(PuTTY, Tera Term, PlatformIO Monitor): ST-LINK VCP 포트, 115200 8N1.

## 2. 필수 측정 (보고서 6장)

| 측정 | 장비 설정 | 기대값 | 캡처 이름 예 |
|---|---|---|---|
| PWM 주파수·듀티 | Scope C1, 10 µs/div, 1 V/div, 트리거 C1 상승 1.65 V, Measure: Frequency, Duty, Pos. Width | 20.00 kHz. 터미널에서 `2`, `5`, `8`을 보내 듀티 20/50/80 %, High 폭 10/25/40 µs | `rb_ad2_pwm_d20/d50/d80.png` |
| 샘플링 주기 | Logic DIO0, Rate 1 MHz (버퍼 16K → 약 16 ms), 트리거 DIO0 엣지 | 주기 2.000 ms (엣지 간격 1.000 ms = 1 kHz) | `rb_ad2_sampling.png` |
| UART 프레임 | Logic DIO1, Rate 2 MHz(약 8 ms), Add → UART, 115200, 8 bit, No parity, 트리거 DIO1 하강 | 비트 폭 8.67 µs, 디코드 문자 `t=...` | `rb_ad2_uart.png` |
| 입력 신호 | Wavegen W1 + Scope C2로 W1과 함께 보기 | 텔레메트리 `min0`, `max0`가 약 650, 2650 mV | `rb_ad2_input_sine.png` |
| RC 되읽기 | Scope C2 (PA1), 50 ms/div | MANUAL 50 %에서 약 1.65 V, `fb_err` ≈ 0 | `rb_ad2_rc.png` |

## 3. 디버깅·가산점용 측정 (실제 문제를 찾을 때)

| 목적 | 방법 |
|---|---|
| IWDG 타임아웃 | Logic DIO0(PB0) + DIO2(PB10), Rate 10 kHz(버퍼 약 1.6 s), 트리거 DIO2 상승. 터미널에 `w` → `w` 직전 마지막 PB10 토글(마지막 리프레시)부터 PB0 토글이 멈추는 순간까지 = t_out. `w` 이후 PB10은 High로 고정되므로 그 상승 엣지(시험 시작)에 커서를 두면 마지막 리프레시까지의 수 ms가 빠진다. f_LSI = 32 × 625 / t_out로 LSI를 역산해 30~60 kHz 범위인지 본다 |
| 샘플링 지터 | Logic DIO0, Rate 10 MHz, 여러 번 캡처해 엣지 간격 최소·최대 비교. TIM3 우선순위를 바꾸기 전·후 비교 |
| 메인 루프 블로킹 | `[연계]` 커밋(블로킹 UART)과 `[DMA]` 커밋(DMA UART)에서 UART 프레임 사이 간격, PB10 대비 전송 시작 지연을 비교 |
| 클럭 확인 | `[설정]` 커밋 펌웨어에서 LD2(DIO3) 주기 = 1.000 s인지. 다르면 SYSCLK 비율이 틀린 것 |

캡처마다 그림 번호, 시간축, 전압축, 채널이 보이게 하고, 보고서에 "이 측정으로 무엇을 확인했고 원인이 어떻게 좁혀졌는지"를 쓴다.
