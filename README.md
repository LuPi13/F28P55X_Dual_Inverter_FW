# F28P55X 듀얼 인버터 펌웨어

LAUNCHXL-F28P55X를 꽂아 쓰는 자작 듀얼 3상 인버터 보드(48 V, 모터 2개)의 제어 펌웨어.
제어는 기존 STM32G474 펌웨어(홀 + EEMF Luenberger observer/PLL 센서리스 FOC, CANopen CiA 402)를 옮기고, 하드웨어 계층은 C2000 driverlib으로 새로 쓴다.

## 문서 목록 (`docs/`)

| 파일 | 내용 |
|---|---|
| [01_hardware_overview.md](docs/01_hardware_overview.md) | 보드 구성, 전원, 신호 흐름, **as-built 변경**, LaunchPad 점퍼·스위치 설정 |
| [02_pin_map.md](docs/02_pin_map.md) | **MCU 핀 배정 전체**: ePWM, ADC 채널·모듈, CMPSS mux, 홀 GPIO, 초퍼 GPIO, 쓰면 안 되는 핀 |
| [03_sensing_scaling.md](docs/03_sensing_scaling.md) | **ADC 카운트 → SI 환산**: 상전류(ACS725), 버스 전압, 홀 논리, 보정 절차 |
| [04_protection_and_safety.md](docs/04_protection_and_safety.md) | 보호 계층(하드웨어 초퍼, CMPSS 과전류, 소프트웨어 트립), 전압 문턱 순서, 디버그 정지 동작 |
| [05_g474_port_plan.md](docs/05_g474_port_plan.md) | G474 펌웨어 구조와 F28P55x 이식 대응표, C28x 함정, CPU 시간 |
| [06_ti_c2000_reference.md](docs/06_ti_c2000_reference.md) | STM32 ↔ C2000 용어, CCS·C2000Ware 사용법, TI 예제에서 가져올 것과 버그 |
| [07_bringup_plan.md](docs/07_bringup_plan.md) | **단계별 시운전 순서**와 단계마다 확인할 측정 |
| [90_open_questions.md](docs/90_open_questions.md) | 펌웨어 쪽 미정 사항 |

## 출처 표기 규칙

`<…>` 이름의 실제 경로는 `AGENTS.md` "경로" 표에 있다.

| 태그 | 원본 |
|---|---|
| `[HW-nn]` | 하드웨어 설계 KB 사본 `input/board/hw_docs/nn_*.md` (§ 또는 R번호) |
| `[HW-SCH]` | 회로도 PDF `input/board/F28P55X_Dual_Inverter.pdf` (2026-12-18 출력, as-built 반영) |
| `[HW-PCB]` | `PCB_v1.PcbDoc` (하드웨어 설계 PC에만 있음, 사본 없음) |
| `[DS-…]` | `input/datasheets/` 데이터시트 |
| `[TI-BRD]` / `[TI-PIN]` / `[TI-SCH-n]` | LaunchPad SysConfig 보드 JSON / 핀맵 카드 SPAZ056 / LaunchPad 회로도 SPRR499 n쪽 (`input/launchpad/`) |
| `[DL]` | C2000Ware 26.02 driverlib `<C2000WARE>\driverlib\f28p55x\driverlib\` (파일명) |
| `[TI-EX]` | TI 듀얼 모터 예제 `<TI_DUAL_EX>` (파일:줄) |
| `[G474-…]` | `<G474>` 최신 로컬 작업본 (파일). 줄 번호가 붙은 것은 하드웨어 KB 작성 때 커밋 47d8804(2026-10-27)에서 읽은 값이라 지금은 어긋날 수 있다 |
| `[U-날짜]` | 사용자(전완) 확정 |
| `[C]` | Claude의 계산·의견 (검증 전) |

## 현재 상태

- 2026-12-18: 인버터 보드 **납땜 완료** [U-2026-12-18]. 부품 대체로 R32 = 180 kΩ, R38 = 8.06 kΩ 실장 → 하드웨어 초퍼 문턱 ON 54.66 V / OFF 51.96 V (계산, 실측 전) [HW-21 §5-1].
- 2026-12-18: 이 펌웨어 문서 세트 작성 (하드웨어 KB에서 펌웨어에 필요한 것만 추림).
- 2026-12-18: 하드웨어 자료 사본을 `input/`에 넣음 (회로도 PDF, 하드웨어 KB 문서, LaunchPad 자료, 데이터시트 8종). 경로는 `AGENTS.md` 경로 표 한 곳에서 관리.
- 2026-12-18: CCS 프로젝트는 C2000Ware `empty_driverlib_project`에서 시작 [U-2026-12-18].
- 2026-12-18: **펌웨어 1차 작성** — G474 Algorithm·Control·App 이식 + C2000 Platform 새로 작성, 모터 2벌. CCS 4개 빌드 구성 모두 0 오류·0 경고 (headless 빌드). **실기 시험은 아직 안 함.** 이식 내용과 잠정 결정은 `docs/05` §6, 시험 방법은 `docs/07` §6.
- 다음: `docs/07_bringup_plan.md` 1–2단계 (LaunchPad 단독 → 보드 장착, VBUS 0 V)에서 `CPU1_LAUNCHXL_RAM` 빌드로 PWM·ADC·홀·ISR 시간을 확인. 미정 사항은 `docs/90`.

## 저장소

- git 저장소 루트는 이 프로젝트 폴더(`<FW>`), 브랜치 `main` [U-2026-12-18]. 원격 `origin` = https://github.com/LuPi13/F28P55X_Dual_Inverter_FW [U-2026-12-18].
- 빌드 결과물(`CPU1_*/`)과 CCS 임시 파일은 `.gitignore`로 뺀다. SysConfig 생성 파일도 빌드 폴더 안에 생기므로 버전 관리하지 않고 `c2000.syscfg`만 관리한다.

## 코드 구조

| 위치 | 내용 |
|---|---|
| `main.c` | 모터 객체 2벌(`motor1`, `motor2`) 연결, ADC ISR 2개(20 kHz), 1 kHz scheduler ISR(CPU Timer1), main loop |
| `Core/Algorithm/` | G474에서 그대로: transform, svpwm, PI, filter, rate limiter |
| `Core/Control/` | G474에서 그대로: FOC, motor control, 홀 decoder/estimator, EEMF observer, PLL, feedback selector |
| `Core/Config/` | G474 기반. 20 kHz에 맞춰 sampling 주기·전류 PI gain 변경 |
| `Core/App/` | G474 기반. 모터별 debug observer·command source, open-loop 시험 상태, hardware 과전류 fault 추가 |
| `Core/Platform/` | **C2000 driverlib으로 새로 씀**: `pwm_driver`(ePWM + CMPSS trip), `adc_driver`, `hall_driver`(ISR GPIO sampling), `cordic_driver`(TMU), `cycle_counter_driver`(CPU Timer2), `board_config`(모터1/2 하드웨어 표) |
| `Core/Common/c28x_compat.h` | G474 코드용 C28x 호환 정의 (`uint8_t`, `__DMB`). 컴파일 옵션 `--preinclude`로 모든 파일에 들어감 |
| `28p55x_generic_*_lnk.cmd` | TI 기본 링커 파일에서 `.text`·`.bss`·스택 배치를 넓힘 |
