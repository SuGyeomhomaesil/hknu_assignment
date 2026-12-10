# 디버깅 기록

한 건마다 **증상 → 가설 → 확인 → 원인 → 조치 → 결과** 순서로 적는다. 실제로 겪은 일만 기록하며, 보고서 5장과 같은 내용이다. 캡처 파일은 `docs/img/`에 있다.

AD2로 확인한 건은 그림 번호와 측정 조건(시간축, 전압축, 채널)을 함께 적는다. 아래 3건은 터미널(UART) 출력으로 확인한 건이다.

---

## 건 1. 펌웨어 업로드 실패 (OpenOCD LIBUSB_ERROR_NOT_FOUND)

| 항목 | 내용 |
|---|---|
| 날짜 / 환경 | 2026-12 / Nucleo-F103RB, PlatformIO |
| 증상 | PlatformIO Upload가 `libusb_open() failed with LIBUSB_ERROR_NOT_FOUND`, `Error: open failed`, `** OpenOCD init failed **`로 실패하고 보드에 펌웨어가 올라가지 않았다. 빌드는 성공했다. |
| 가설 | (a) USB 케이블이 충전 전용이다. (b) PC에 ST-LINK 드라이버가 없거나 OpenOCD가 쓰는 libusb에 바인딩되지 않았다. (c) 보드의 ST-LINK 점퍼(CN2)가 빠졌다. (d) 다른 프로그램이 ST-LINK를 점유하고 있다. |
| 확인 | 오류 로그가 `open failed`(장치 열기 단계)에서 멈춘 것이므로, 칩에 SWD로 접속하는 단계(`init mode failed`)까지 가지 못했다. 따라서 펌웨어나 클럭이 아니라 PC와 ST-LINK 사이의 USB 접근 문제로 좁혀졌다. |
| 원인 | PC의 OpenOCD가 ST-LINK USB 장치를 열지 못했다. (케이블과 드라이버 중 실제 원인은 직접 확인해서 적는다.) |
| 조치 | OpenOCD를 거치지 않고, 빌드된 `firmware.bin`을 ST-LINK가 만든 USB 드라이브(NODE_F103RB)에 끌어 놓아 플래시했다. |
| 결과 | 터미널에 텔레메트리가 100 ms 간격으로 출력되어 펌웨어가 정상 실행됨을 확인했다. (캡처: [rb_term_boot.png](img/rb_term_boot.png), [rb_term_3v3.png](img/rb_term_3v3.png)) |

---

## 건 2. PA1(ch1) 값이 PWM을 따라가지 않음

| 항목 | 내용 |
|---|---|
| 날짜 / 환경 | 2026-12 / Nucleo-F103RB, UART 터미널 |
| 증상 | 듀티 99.9 %일 때 `ch1 = 2327`, `fb_err = -972`(기대 3300 mV), 듀티 50 %일 때 `ch1 = 2327`, `fb_err = 677`(기대 1650 mV), 듀티 0 %일 때 `ch1 = 1000`, `fb_err = 1000`(기대 0 mV)이 나왔다(캡처: [rb_term_3v3_norc.png](img/rb_term_3v3_norc.png), [rb_term_manual.png](img/rb_term_manual.png), [rb_term_gnd.png](img/rb_term_gnd.png)). |
| 가설 | (a) ADC 환산식이나 CH1 변환 순서가 틀렸다. (b) TIM1 듀티가 실제로 바뀌지 않는다. (c) PA1에 RC 필터를 연결하지 않아 핀이 떠 있다. |
| 확인 | PA0를 3V3에 연결하면 `ch0 = 3300`, GND에 연결하면 `ch0 = 0`이 나와 ADC 환산식과 CH0 변환은 정상이다(가설 a 배제). `ccr`이 3599, 1800, 0으로 계산대로 바뀌므로 듀티 설정도 정상이다(가설 b 배제). 한편 `ch1`은 듀티가 99.9 %와 50 %일 때 같은 2327이고 0 %일 때만 1000으로 바뀌었다. PWM이 바뀌는데 값이 따라가지 않으므로 PA1은 PWM과 연결되어 있지 않다. |
| 원인 | 이 시점에 PA8 → RC 필터 → PA1 배선을 하지 않아 PA1이 떠 있었다. 떠 있는 핀은 이전 변환의 잔류 전하로 값이 정해진다. |
| 조치 | RC 필터(10 kΩ, 1 µF)를 PA8과 PA1 사이에 달아 재측정한다. (재측정 결과는 직접 적는다.) |
| 결과 | **RC 재측정은 하지 못했다.** 2026-12-09 실습실에 10 kΩ 저항과 1 µF 커패시터가 없어 RC 필터를 달 수 없었다. 이날도 PA1은 떠 있는 상태였고, AUTO 모드에서 `ch1`이 1174~1982 mV 사이를 오가며 `fb_err`가 ±540~840 mV로 컸다. 예: 입력 DC 2.5 V일 때 `ch1 = 1982`, `fb_err = -539`(그림 [`rb_ad2_pwm_follow_hi.png`](img/rb_ad2_pwm_follow_hi.png)), 입력 DC 0.8 V일 때 `ch1 ≈ 1381`, `fb_err ≈ 556`(그림 [`rb_ad2_pwm_follow_lo.png`](img/rb_ad2_pwm_follow_lo.png)). 값이 듀티와 무관하게 크게 어긋나는 것은 원인 분석(플로팅 입력)과 맞는다. RC 되읽기(`fb_err`) 검증은 **미완료 항목**으로 남기고 보고서 결론의 한계에 적는다. |

---

## 건 3. GitHub push 인증 실패

| 항목 | 내용 |
|---|---|
| 날짜 / 환경 | 2026-12 / Git(HTTPS), GitHub |
| 증상 | `git push -u origin main`이 `remote: Invalid username or token. Password authentication is not supported for Git operations.`, `fatal: Authentication failed`로 거절되었다. |
| 가설 | (a) 원격 주소가 잘못되었다. (b) 계정 인증 방식이 틀렸다. |
| 확인 | `git remote -v`로 원격 주소가 저장소 주소와 같음을 확인했다(가설 a 배제). 오류 문구가 비밀번호 인증 미지원을 직접 알려 준다. |
| 원인 | GitHub는 HTTPS push에 계정 비밀번호를 지원하지 않는다. 비밀번호 자리에 토큰이 필요했다. |
| 조치 | fine-grained personal access token을 만들어(이 저장소만, Contents 읽기·쓰기 권한, 만료 30일) 비밀번호 자리에 입력했다. |
| 결과 | push가 성공하여 커밋이 GitHub에 올라갔다. |

---

## AD2 실측 디버깅 (2026-12-07 실습실)

아래 3건은 Analog Discovery 2(WaveForms 3.18.1)로 확인한 건이다. 캡처 파일은 `dbg1_*` ~ `dbg3_*`이며, 각 캡처 아래쪽 상태 표시줄에 장비 일련번호가 보인다. 이날은 AD2를 한 대로 계속 쓰지 못하고 바꿔 가며 측정했다.

| 시각(캡처 기준) | 화면에 표시된 장비 | 사용한 캡처 |
|---|---|---|
| 19:16 무렵 | Discovery2 C SN:210321AA1AF5 | `rb_ad2_pwm_d50/d20/d80.png` |
| 20:19 | Discovery2 C SN:210321AA1AF6 | `dbg2_before.png` |
| 20:42 이후 | Discovery2 C SN:210321A360F4 | `dbg3_before_a0.png`, `dbg3_before.png`, `dbg3_after.png` |

---

## 건 4. UART 신호를 Arduino D1 핀에서 찾지 못함 (AD2 디버깅 1)

| 항목 | 내용 |
|---|---|
| 날짜 / 환경 | 2026-12-07 / Nucleo-F103RB, AD2 Logic (DIO1), 115200 8N1 |
| 증상 | 터미널에는 텔레메트리가 정상 출력되는데, AD2 Logic의 DIO1을 Arduino 헤더 D1에 연결하자 DIO1(Data)이 한 번도 변하지 않았다(그림 [`dbg1_before.png`](img/dbg1_before.png), 20 ms/div, 20 kHz 샘플링). |
| 가설 | (a) 로직 분석기 설정(트리거, 샘플링 속도)이 잘못되었다. (b) 프로브를 잡은 핀에 PA2(USART2_TX)가 실제로 연결되어 있지 않다. |
| 확인 | 같은 설정에서 DIO0 채널에는 신호가 정상으로 잡혀 분석기 자체는 동작했다(가설 a 배제). Nucleo-64 회로도에서 PA2/PA3는 기본 상태로 ST-LINK 가상 COM 포트에 연결되어 있고, Arduino D0/D1로 가는 솔더 브리지(SB62, SB63)는 열려 있다. 즉 기본 보드에서는 D1이 PA2와 연결되어 있지 않다. |
| 원인 | 프로브를 PA2가 나오지 않는 D1에 연결했다. |
| 조치 | 같은 PA2 신호가 지나가는 ST-LINK 쪽 CN3 RX 핀에 DIO1을 연결했다. |
| 결과 | DIO1에 텔레메트리 묶음이 주기적으로 나타났다(그림 [`dbg1_after.png`](img/dbg1_after.png), 20 ms/div). 시간축을 200 µs/div, 2 MHz로 줄이자 UART 디코더가 `,min0=1631,`를 해독했고, 10문자 구간 ΔX = 867.9 µs로 비트 폭 8.68 µs(115200 bps 기대값 8.68 µs)를 확인했다(그림 [`rb_ad2_uart.png`](img/rb_ad2_uart.png)). |

---

## 건 5. Scope C2가 A0에서 0 V로 측정됨 (AD2 디버깅 2)

| 항목 | 내용 |
|---|---|
| 날짜 / 환경 | 2026-12-07 / Nucleo-F103RB, AD2 Wavegen W1(사인 2 Hz) → A0(PA0), Scope C2 = A0 |
| 증상 | Scope C2가 Maximum −0.27 mV, Minimum −2.96 mV로 사실상 0 V였다(그림 [`dbg2_before.png`](img/dbg2_before.png), 100 ms/div, 500 mV/div, 오프셋 −1.65 V). 그런데 같은 시점 터미널의 `ch0`은 801 → 1444 → 2489 → … 로 사인을 따라 변했다(그림 [`dbg2_terminal.png`](img/dbg2_terminal.png)). |
| 가설 | (a) W1 출력이 꺼져 있다. (b) C2 설정(채널, 오프셋)이 잘못되었다. (c) C2 프로브가 A0와 접촉하지 않는다. |
| 확인 | 보드의 `ch0`이 사인을 따라가므로 W1은 출력 중이고 A0까지 신호가 들어간다(가설 a 배제). 따라서 문제는 C2 쪽 연결로 좁혀졌다. 배선을 보니 W1 선과 C2(2+) 선 두 가닥을 암 헤더 한 구멍에 함께 꽂아 두어, 2+ 선이 헤더 접점에 제대로 닿지 않았다. |
| 원인 | 헤더 한 구멍에 두 선을 끼워 C2 프로브 접촉이 불량했다. |
| 조치 | W1과 2+를 수-수 점퍼로 먼저 묶고, 그 한 가닥만 A0에 꽂았다. |
| 결과 | C2에 2 Hz 사인이 잡혔다. Maximum 2.7385 V, Minimum 0.73551 V(그림 [`dbg2_after.png`](img/dbg2_after.png) = `rb_ad2_input_sine.png`, 100 ms/div, 500 mV/div). 설정값(1.65 V ± 1 V → 0.65~2.65 V)보다 약 +90 mV 높다. 보드 쪽 `max0` ≈ 2735 mV, `min0` ≈ 717~736 mV와 스코프 값이 일치한다. |

---

## 건 6. PWM이 입력을 따라가지 않고, C1에 결합 스파이크만 보임 (AD2 디버깅 3)

| 항목 | 내용 |
|---|---|
| 날짜 / 환경 | 2026-12-07 / Nucleo-F103RB, Scope C1 = PA8(D7), C2 = A0, 10 µs/div |
| 증상 | (1) AUTO 모드에서 PWM은 나오지만 듀티가 입력 사인과 무관하게 일정했다(그림 [`dbg3_before_a0.png`](img/dbg3_before_a0.png), C1 PosDuty 47.368 %). 이때 터미널 `ch0`은 1739 부근에 머물렀다. (2) 다시 연결한 뒤에는 C1이 0 V 평탄선에 스파이크만 보였고 PosDuty 값(99.960 %)도 의미가 없었다(그림 [`dbg3_before.png`](img/dbg3_before.png)). |
| 가설 | (a) 펌웨어 ADC→PWM 연계가 동작하지 않는다. (b) A0 입력이 떠 있다. (c) C1 프로브가 PA8에 접촉하지 않는다. |
| 확인 | `ch0` ≈ 1739는 입력을 연결하지 않았을 때 나오던 값과 같아 A0 점퍼가 떠 있음을 의심했다. C1에 보인 것은 PWM 엣지 시점의 결합 스파이크뿐이어서 프로브가 핀에 닿지 않은 상태로 판단했다. 또 바꾼 AD2에서는 프로브 리드 색이 반대로 꽂혀 있었다. 펌웨어를 분리해 확인하려고 MANUAL 50 %(`5` 입력)로 고정해 측정했다. |
| 원인 | A0 점퍼 접촉 불량(입력 플로팅)과 C1 프로브 미접촉(리드 색 반대 포함). 펌웨어 문제는 아니었다. |
| 조치 | A0 점퍼와 C1 프로브를 다시 꽂고, 리드 색을 확인해 바로잡았다. |
| 결과 | MANUAL 50 %에서 C1에 0~3.3 V 구형파가 잡혔고 PosDuty 50.010 %였다(그림 [`dbg3_after.png`](img/dbg3_after.png), 10 µs/div, C1 1 V/div). |

---

## AD2 재측정 디버깅 (2026-12-09 실습실)

12/07 기록을 바탕으로 보드에 꽂기 전 AD2 자체 점검(W1을 C1·C2에 직접 연결)을 먼저 했다. W1 사인(1.65 V ± 1 V, 2 Hz)을 C1은 2.652 / 0.648 V, C2는 2.653 / 0.647 V로 측정해 기대값 2.65 / 0.65 V와 일치했다. 12/07에 보인 약 +88 mV 오프셋은 이날 다시 나타나지 않았다. 스코프 트리거는 Normal, Rising, Level 1.65 V로 바꿨다.

---

## 건 7. A0 입력이 사인이 아니라 0.1~0.46 V에 1 ms 스파이크로 보임 (AD2 디버깅 4)

| 항목 | 내용 |
|---|---|
| 날짜 / 환경 | 2026-12-09 / Nucleo-F103RB, AD2 Wavegen W1(사인 2 Hz, 1.65 V ± 1 V) → A0(PA0), Scope C2 = A0 |
| 증상 | 자체 점검에서 정상이던 W1을 A0에 연결하자 C2가 0.1~0.46 V 범위에 머물고, 1 ms 간격의 스파이크만 보였다. 기대값은 0.65~2.65 V 사인이다. (이 상태의 캡처는 남기지 못했다.) |
| 가설 | (a) W1 출력이 꺼져 있다(Wavegen이 Run 상태가 아님). (b) W1 선이 A0에 닿지 않아 A0가 떠 있다. (c) 펌웨어가 PA0를 출력으로 구동한다. |
| 확인 | 보드에 꽂기 직전 같은 W1이 C1·C2에서 정상 사인이었으므로 AD2 자체 고장은 아니다. 스파이크 간격 1 ms는 ADC 샘플링 주기(TIM3 1 kHz)와 같다. 떠 있는 핀에는 ADC가 샘플할 때마다 샘플·홀드 커패시터의 전하가 그대로 보이므로, A0에 외부 신호가 걸려 있지 않다는 뜻으로 판단했다. 같은 펌웨어로 12/07에 A0가 사인을 따라갔으므로 (c)는 배제했다. |
| 원인 | W1 선이 A0에 제대로 접촉하지 않았고 Wavegen도 실행 상태가 아니어서, A0가 떠 있었다(가설 a, b). |
| 조치 | W1 점퍼를 A0에 다시 꽂고 Wavegen의 Run을 눌러 출력 상태를 확인했다. |
| 결과 | C2에 2 Hz 사인이 잡혔다. Maximum 2.6817 V, Minimum 0.67671 V(그림 [`rb_ad2_input_sine.png`](img/rb_ad2_input_sine.png), 200 ms/div, 500 mV/div, 트리거 Normal, Rising 1.65 V). 기대값 0.65~2.65 V보다 약 +30 mV 높아, 12/07의 +88 mV보다 작다. 사인 위의 굵은 띠는 PWM 결합 노이즈로 보인다. |

---

## 건 8. IWDG 시간 측정에서 Logic 캡처가 끝나지 않거나 일부만 잡힘 (AD2 디버깅 5)

| 항목 | 내용 |
|---|---|
| 날짜 / 환경 | 2026-12-09 / AD2 Logic, DIO0 = PB0(샘플링 마커), DIO2 = PB10(블록 마커), 10 kHz 샘플링, 트리거 DIO2 상승 엣지, 터미널에서 `w` 입력 |
| 증상 | (1) 트리거 상태가 "Armed"에 머물러 캡처가 끝나지 않았다. (2) 캡처가 되더라도 Screen 모드에서는 마지막 리프레시부터 리셋까지 구간이 화면에 다 들어오지 않았다. |
| 가설 | (a) 측정하려는 구간(약 0.5 s)과 그 앞뒤가 캡처 창보다 길다. (b) 트리거 조건이 `w` 입력 시점과 맞지 않는다. |
| 확인 | 기본 버퍼 4096샘플을 10 kHz로 잡으면 캡처 창은 0.41 s이다. IWDG 타임아웃 설계값 0.5 s(LSI 편차 포함 0.33~0.67 s)보다 짧아 한 번에 담을 수 없다(가설 a). 샘플링 속도를 올리면 창이 더 짧아진다. |
| 원인 | 캡처 창이 측정 구간보다 짧았다. "Armed"에서 멈춘 정확한 원인은 따로 확인하지 못했다. |
| 조치 | Logic을 **Record 모드, 50 k 샘플, 10 kHz**(캡처 창 5 s, 분해능 0.1 ms)로 바꾸고 `w`를 입력한 뒤 기록했다. |
| 결과 | 커서 ΔX = 492.6 ms를 얻었다(그림 [`rb_ad2_iwdg.png`](img/rb_ad2_iwdg.png), 200 ms/div). 그런데 펌웨어는 `w` 이후 PB10을 High로 고정하므로, X1의 DIO2 상승 엣지는 마지막 리프레시가 아니라 `w` 시험 시작 시점이다. 마지막 리프레시는 그 직전의 짧은 Low 구간이 시작되는 하강 엣지이며, 화면 판독으로 X1보다 약 11 ms(±2 ms) 앞선다. 따라서 타임아웃은 약 0.50 s(근사, 설계 대비 약 +1 % 이내), 역산 f_LSI ≈ 39.7 kHz다(2026-12-10 정정). 재부팅 메시지에 `reset cause: IWDG (CSR=0x24000000)`가 찍혀 IWDG 리셋임을 확인했다. |

---

## 앞으로 기록할 만한 지점 (실제로 일어났을 때만 위에 추가)

1. **클럭**: 부팅 메시지가 안 나오거나 LD2가 1 Hz가 아님. AD2로 LD2(PA5) 주기를 재면 SYSCLK 비율을 역산할 수 있다.
2. **PWM 주파수·듀티**: PA8 측정값이 20 kHz, 계산 듀티와 다름.
3. **샘플링 주기 지터**: PB0 엣지 간격이 1 ms에서 흔들림. AD2 로직 분석기로 최소·최대 간격을 잰다.
4. **UART**: 글자가 깨지거나 줄이 빠짐. AD2 UART 디코더로 비트 폭(8.67 µs)을 확인한다.
5. **IWDG**: `w` 명령 후 리셋까지 시간이 0.5 s와 다름. PB0·PB10을 로직 분석기로 동시에 본다.
6. **ADC**: RC 연결 후 `fb_err`가 큼. AD2 스코프로 PA0·PA1 전압과 텔레메트리 값을 비교한다.

---

## Proteus 시뮬레이션 디버깅

## 건 P1. Proteus에서 MCU가 아무것도 출력하지 않음 (HSE 바이패스 기동 실패)

| 항목 | 내용 |
|---|---|
| 날짜 / 환경 | 2026-12-09 / Proteus 8.13, STM32F103C8 모델(교수님 예제 `03_ADC/04_ADC_DMA_TimTrigger` 회로), Program File = 실보드용 `firmware.elf`, Crystal Frequency 8 MHz |
| 증상 | 시뮬레이션을 시작해도 가상 터미널에 부팅 메시지가 없고, PA8(PWM)·PB0·PB10·PA5가 모두 평탄했다. |
| 가설 | (a) Program File 경로가 틀려 펌웨어가 안 올라갔다. (b) 클럭 초기화에서 멈췄다. (c) UART 배선(PA2/PA3)이 틀렸다. |
| 확인 | UART뿐 아니라 GPIO 마커까지 전부 평탄하므로 주변장치 초기화 이전에 멈춘 것으로 좁혔다(c 배제). 실보드 `SystemClock_Config`는 HSE **바이패스**(ST-LINK MCO 8 MHz를 OSCIN으로 받음)를 쓰는데, Proteus 회로에는 OSCIN에 들어오는 클럭이 없다. 그러면 `HAL_RCC_OscConfig`가 HSERDY를 기다리다 타임아웃으로 `HAL_TIMEOUT`을 돌려주고 `Error_Handler`(인터럽트 끄고 무한 루프)로 들어간다. 교수님 예제는 HSI + PLL을 써서 이 문제가 없다. OSCIN에 8 MHz DCLOCK을 달아 보니 기동은 되지만 CPU 부하 경고(시뮬레이션이 실시간보다 크게 느림)가 떠 실습에 쓸 수 없었다. |
| 원인 | 실보드 전용 클럭 설정(HSE 바이패스)을 외부 클럭이 없는 시뮬레이션 회로에 그대로 사용했다(가설 b). |
| 조치 | PlatformIO에 `env:proteus`(`-DSIM_HSI`)를 추가했다. 이 빌드는 HSI 8 MHz /2 × 16 = **SYSCLK 64 MHz**로 기동하고, TIM1 ARR(3199)·TIM3 PSC(63)를 SYSCLK에서 계산해 PWM 20 kHz, ADC 트리거 1 kHz를 그대로 유지한다. 실보드 빌드(`env:nucleo_f103rb`)는 72 MHz, ARR 3599, PSC 71로 바뀌지 않는다. DCLOCK은 회로에서 지웠다. |
| 결과 | HSI 빌드로 바꿔도 여전히 무출력이었다. 아래 건 P2로 이어진다. |

## 건 P2. HSI 빌드도 무출력 (복사한 Proteus 프로젝트 설정, DBGMCU 접근)

| 항목 | 내용 |
|---|---|
| 날짜 / 환경 | 2026-12-09 / Proteus 8.13, `env:proteus` ELF |
| 증상 | 클럭을 교수님 예제와 같은 HSI/2 × 16으로 바꿨는데도 터미널이 비어 있고 스코프 A~D가 모두 평탄했다(20 ms/div). |
| 가설 | (a) Proteus 프로젝트 설정 문제. (b) 교수님 예제에 없는 초기화 코드(DBGMCU, IWDG, TIM1)를 모델이 처리하지 못한다. |
| 확인 | 문제를 둘로 나눴다. ① 복사해서 고친 프로젝트(OSC Frequency 0 → 8 MHz, DCLOCK 추가 후 삭제 등)에 **교수님 예제 ELF**를 넣어도 무출력이었다. 반면 **손대지 않은 원본 `.pdsprj`**(OSC 0, Clock Scale 8 Times)에서는 교수님 ELF가 정상 출력했다. 따라서 복사본 설정이 하나의 원인이다(가설 a). ② 그 원본 회로에 우리 ELF를 넣으면 여전히 무출력이었다. 부팅 메시지 전에 실행되는 코드 중 교수님 예제에 없는 것은 `__HAL_DBGMCU_FREEZE_IWDG()`(DBGMCU->CR 쓰기), IWDG 초기화, TIM1 초기화였다. 멈춘 위치를 보려고 Proteus 빌드에만 USART2 레지스터 직접 출력으로 `[SIM] ...` 단계 표시와 Error_Handler·HardFault 출력을 넣고, 1순위 후보인 DBGMCU 쓰기를 Proteus 빌드에서 뺐다. |
| 원인 | (a) 복사본 프로젝트의 설정 변경. (b) Proteus STM32F103 모델에서 DBGMCU 레지스터 쓰기가 처리되지 않아 부팅 메시지 전에 멈춘 것으로 판단한다. DBGMCU를 뺀 것 말고는 초기화 순서와 내용이 같은데 정상 동작했으므로 이 판단과 맞는다. |
| 조치 | 원본 `.pdsprj`를 기준으로 쓰고 MCU 속성은 Program File만 바꾼다(OSC 0 유지, OSCIN에 아무것도 달지 않음). 펌웨어는 `SIM_HSI` 빌드에서 DBGMCU 쓰기를 생략한다. 이 기능은 디버거로 CPU를 멈췄을 때 IWDG를 세우는 것이라 시뮬레이션에는 필요 없다. `[SIM]` 단계 출력은 Proteus 빌드에만 남겨 둔다. |
| 결과 | 원본 회로 + `env:proteus` ELF에서 텔레메트리가 100 ms마다 출력되었고(`t=0.5 … t=2.2, mode=A, ch0=1485, duty=44.9`), 스코프 A(PA8)에 PWM이 나왔다. |

## 건 P3. Proteus IWDG 시험: 리셋은 되지만 리셋 원인이 POWER-ON, 시간도 다름 (시뮬레이션 한계)

| 항목 | 내용 |
|---|---|
| 날짜 / 환경 | 2026-12-09 / Proteus 8.13, 원본 `.pdsprj` + `env:proteus` ELF, 가상 터미널에서 `w` 입력 |
| 증상 | `IWDG test: refresh stopped at t=23573 ms` 뒤에도 텔레메트리가 `t=24.9`까지 나온 다음 `[SIM] reset …`부터 다시 부팅했다. 그런데 부팅 메시지가 `reset cause: POWER-ON (CSR=0x0C000000)`였다. 실보드는 `reset cause: IWDG (CSR=0x24000000)`이다. |
| 가설 | (a) 펌웨어의 리셋 원인 판별이 틀렸다. (b) Proteus 모델이 IWDG 리셋 때 RCC_CSR의 IWDGRSTF를 세우지 않는다. |
| 확인 | CSR=0x0C000000은 PINRSTF(bit 26)와 PORRSTF(bit 27)만 1이고 IWDGRSTF(bit 29)는 0이다. `reset_cause_str()`는 IWDGRSTF를 가장 먼저 검사하므로, 비트가 섰다면 IWDG로 표시됐을 것이다. 같은 펌웨어가 실보드에서는 IWDG로 표시했다(건 8). 따라서 (a)는 배제된다. 리셋 시점은 리프레시 중단(23.573 s) 뒤 약 1.33~1.43 s(마지막 텔레메트리 24.9 s, 다음 줄 25.0 s 전)로, 설계값 0.5 s(LSI 30~60 kHz 범위에서 0.33~0.67 s)보다 길다. 이 값으로 역산한 f_LSI는 32 × 625 / 1.38 s ≈ 14.5 kHz로 실제 칩 범위를 벗어난다. |
| 원인 | Proteus STM32F103 모델의 한계다. IWDG 만료 시 전체 리셋(POR+PIN)으로 처리하여 IWDGRSTF가 남지 않는다. 또 LSI 또는 IWDG의 타이밍을 실제와 다르게 모델링한다(가설 b). |
| 조치 | 펌웨어는 고치지 않는다. 시뮬레이션에서는 "리프레시를 멈추면 리셋된다"는 동작만 확인하고, **타임아웃 시간과 리셋 원인은 실보드 측정값을 기준**으로 삼는다. |
| 결과 | 기준 결과(실보드, 건 8): 마지막 리프레시 → 리셋 약 0.50 s(`w` 시점부터 492.6 ms + 약 11 ms, 화면 판독 근사), `reset cause: IWDG (CSR=0x24000000)`. Proteus는 리셋 발생만 확인(1차 약 1.4 s, 시연 영상 재녹화 때 2차 약 0.9 s(중단 t=6108 ms 뒤)로 실행마다 달라짐, 리셋 원인 POWER-ON). 같은 화면에서 Proteus 부팅 메시지 `SYSCLK=64000000 Hz, PCLK1=32000000 Hz, PCLK2=64000000 Hz`, `PWM: TIM1_CH1(PA8) 20000 Hz, ARR=3199, CCR1=1600`, `ADC: TIM3 TRGO 1000 Hz`를 확인했다. |

## 건 P4. Proteus RC 되읽기가 듀티의 반대로 나옴 (TIM1 PWM 출력 반전, 시뮬레이션 한계)

| 항목 | 내용 |
|---|---|
| 날짜 / 환경 | 2026-12-10 / Proteus 8.13, `env:proteus` ELF, PA8 ─ 10 kΩ ─┬─ PA1(AD1), 1 µF ─ GND, MANUAL 모드 |
| 증상 | 50 %에서는 `ch1 = 1644`, `fb_err = −6`으로 맞았다. 그런데 20 %(`ccr=640`)에서는 `ch1 = 2636`, `fb_err = 1976`이었고, 60 %(`ccr=1920`)에서는 `ch1 = 1314`, `fb_err = −666`이었다. 기대값은 각각 660 mV, 1980 mV다. |
| 가설 | (a) 펌웨어의 PWM 극성 또는 모드 설정이 반대다. (b) RC 배선이 PA8이 아닌 다른 핀에 연결됐다. (c) Proteus TIM1 모델이 출력을 반전한다. |
| 확인 | 측정값이 (1 − D) × 3.3 V와 맞는다(20 % → 2640 mV, 60 % → 1320 mV, 차이 4~6 mV). RC는 핀 파형의 평균을 정확히 내고 있고, 핀의 High 비율만 1 − D다. ① 같은 펌웨어 설정(PWM 모드 1, CC1P = 0)으로 실보드에서 AD2로 잰 PosDuty는 19.999 / 49.998 / 79.996 %였다(`rb_ad2_pwm_d20/d50/d80.png`). 따라서 펌웨어는 정상이다(a 배제). ② `ccr`을 바꿀 때마다 `ch1`이 따라 바뀌므로 RC는 TIM1 출력에 연결되어 있다(b 배제). ③ 앞선 Proteus 스코프 캡처(`sim_pwm_20khz.png`)에서도 텔레메트리 듀티 44.9 %일 때 PA8 High가 약 55 %로 보였다. |
| 원인 | Proteus STM32F103 모델의 TIM1(고급 타이머) PWM 출력이 실제 칩과 반대 극성으로 나온다(가설 c). 50 %에서는 반전돼도 평균이 같아서 드러나지 않았다. |
| 조치 | 펌웨어는 바꾸지 않는다(실보드는 정상). 시뮬레이션의 듀티 값은 1 − D로 읽고, PWM 듀티의 기준 결과는 실보드 AD2 측정값을 쓴다. |
| 결과 | RC 필터와 ADC 되읽기 경로는 시뮬레이션에서 확인되었다. 핀 평균 전압 대비 오차는 6 mV 이내다. 실보드 RC 측정은 부품이 없어 하지 못했으므로(건 2), RC 동작의 근거는 이 시뮬레이션 결과와 계산이다. |

## 건 P5. Proteus에서 PC13 버튼을 눌러도 AUTO → MANUAL로 바뀌지 않음 (CLZ 명령 모델 문제)

| 항목 | 내용 |
|---|---|
| 날짜 / 환경 | 2026-12-10 / Proteus 8.13, `env:proteus` ELF, PC13 ─ BUTTON ─ GND, PC13 ─ 10 kΩ ─ 3.3 V |
| 증상 | AUTO에서 버튼을 누르면 `mode -> AUTO`가 찍히고 그대로 AUTO였다. `m`으로 MANUAL을 만든 뒤 누르면 AUTO로 바뀌었다. 즉 결과가 항상 AUTO였다. |
| 가설 | (a) 한 번 클릭에 인터럽트가 두 번 들어와 두 번 토글된다(누름·뗌 양쪽 엣지). (b) UART `a` 명령이 들어온다. (c) 토글 계산 자체가 틀린다. |
| 확인 | Proteus 빌드에만 진단 출력을 넣었다(PR 12). 클릭마다 `[SIM] src=B btn_irq=3 → 4`, `skip_level=0`이 찍혔다. 모드 변경 원인은 버튼(`B`)이었고, 클릭당 인터럽트는 한 번이며 뗄 때 인터럽트도 없었다. 따라서 (a)와 (b)는 배제된다. 그런데 한 번 토글했는데 결과가 AUTO였다. CI에서 `HAL_GPIO_EXTI_Callback`을 역어셈블해 보니, `mode = (mode == MODE_AUTO) ? MODE_MANUAL : MODE_AUTO;`가 `ldrb r3; clz r3, r3; lsrs r3, r3, #5; strb r3`로 컴파일되어 있었다. 이 식은 r3 = 0이면 CLZ = 32라서 1(MANUAL)이 되고, r3 = 1이면 CLZ = 31이라서 0(AUTO)이 되어야 한다. 관찰된 결과(0 → 0, 1 → 0)는 Proteus CM3 모델이 CLZ(0)을 32로 계산하지 않는다고 보면 정확히 맞는다. |
| 원인 | Proteus STM32F103(CM3) 모델의 CLZ 명령 처리 문제로 판단한다(입력 0일 때 32가 아님). 실제 Cortex-M3는 CLZ(0) = 32라서 실보드에서는 문제가 없다. |
| 조치 | 토글을 `mode = (ctrl_mode_t)((uint32_t)mode ^ 1U);`로 바꿨다. mode는 0/1만 가지므로 동작은 같고, CLZ 대신 EOR로 컴파일된다. 실보드에서도 같은 동작이다. |
| 결과 | CI 역어셈블에서 해당 부분이 `ldrb r3; eor.w r3, r3, #1; strb r3`로 바뀐 것을 확인했다(두 빌드 모두). Proteus에서 버튼을 누를 때마다 `mode -> MANUAL` / `mode -> AUTO`가 번갈아 나오고 텔레메트리 `mode=`도 따라 바뀌었다(2026-12-10). 원인을 확인한 뒤 PR 12의 진단 출력(`[SIM] src=…`)과 눌림 상태 검사는 지웠다(뗄 때 인터럽트는 없었음, `skip_level=0`). |
