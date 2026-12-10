# 회로도

Proteus 회로도를 PNG로 내보내(File → Export Graphics) 이 폴더에 `proteus_schematic.png`로 둔다(RC 10 kΩ·1 µF, PC13 버튼 + 10 kΩ 풀업 포함). 실보드 배선은 아래와 같다.

```
 PA8 (D7) ──┬──────────────► AD2 1+  (PWM 20 kHz)
            │
          [10 kΩ]
            │
 PA1 (A1) ──┼──────────────► AD2 2+  (RC 평균 전압)
            │
          [1 µF]
            │
 GND ───────┴──────────────► AD2 GND, 1−, 2−

 PA0 (A0)  ◄── AD2 W1   (사인 2 Hz, 오프셋 1.65 V, 진폭 1 V)
 PB0 (A3)  ──► AD2 DIO0 (샘플링 마커)
 PA2 (CN10-35 또는 CN3 RX) ──► AD2 DIO1 (UART TX)  ※ Arduino D1에는 연결 안 됨(SB62/63 개방)
 PB10 (D6) ──► AD2 DIO2 (블록 마커)
 PA5 LD2, PC13 B1: 보드 내장
 USB (ST-LINK): 전원, 업로드, VCP 115200 8N1
```

| 부품 | 값 | 연결 |
|---|---|---|
| R1 | 10 kΩ | PA8(D7) ↔ PA1(A1) |
| C1 | 1 µF | PA1(A1) ↔ GND |
