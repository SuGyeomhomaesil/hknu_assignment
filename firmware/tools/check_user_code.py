"""CubeMX 재생성에 지워질 위치에 사용자 코드가 있는지 검사한다.

CubeMX 는 Generate 할 때 USER CODE BEGIN/END 블록 안만 보존한다.
CubeMX 가 관리하는 파일에서 블록 밖에 사용자 식별자(Proteus 빌드용 매크로, 계산 매크로 등)가
있으면 재생성 후 사라지므로 실패로 처리한다. 사용: python tools/check_user_code.py (firmware/ 에서)
"""
import re
import sys
from pathlib import Path

GENERATED = [
    "Core/Src/main.c",
    "Core/Src/stm32f1xx_it.c",
    "Core/Src/stm32f1xx_hal_msp.c",
    "Core/Inc/main.h",
    "Core/Inc/stm32f1xx_it.h",
]
USER_IDENT = re.compile(r"SIM_HSI|SIM_STAGE|sim_diag|SystemClock_Config_Sim|PWM_ARR|PWM_PERIOD|TIM3_PSC|SYSCLK_HZ")
BEGIN = re.compile(r"USER CODE BEGIN")
END = re.compile(r"USER CODE END")

errors = []
for name in GENERATED:
    path = Path(name)
    if not path.exists():
        continue
    inside = False
    for no, line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
        if BEGIN.search(line):
            inside = True
            continue
        if END.search(line):
            inside = False
            continue
        if not inside and USER_IDENT.search(line):
            errors.append(f"{name}:{no}: USER CODE 블록 밖: {line.strip()}")

if errors:
    print("\n".join(errors))
    sys.exit(1)
print("OK: 사용자 코드는 모두 USER CODE 블록 안에 있다")
