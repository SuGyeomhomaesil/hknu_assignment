# Proteus 프로젝트

`proteus.pdsprj` (STM32F103C8 모델)가 이 폴더에 있다. 만드는 방법과 확인할 화면은 [../docs/proteus_guide.md](../docs/proteus_guide.md)를 본다.

- MCU Program File: `..\firmware\.pio\build\nucleo_f103rb\firmware.elf` (상대경로, 이 폴더 기준)
  - 주의: 현재 `proteus.pdsprj`에는 `.pio\build\nucleo_f103rb\firmware.elf`로 저장되어 있어 이 폴더 기준으로는 ELF를 찾지 못한다. Proteus에서 MCU 속성의 Program File을 위 경로로 다시 지정하고 저장해야 한다(절대경로 `C:\Users\...`는 쓰지 않는다).
- 클럭: 8 MHz → PLL × 9 = 72 MHz
