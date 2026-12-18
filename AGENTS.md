# AGENTS.md — F28P55X 듀얼 인버터 펌웨어

AI agent(Claude Code, Codex 등)가 이 펌웨어 프로젝트에서 작업할 때 읽는 진입점이다. `CLAUDE.md`는 이 파일을 불러오기만 한다.

## 프로젝트 한 줄 요약

TI **LAUNCHXL-F28P55X**(TMS320F28P550SJ9, C28x 150 MHz + CLA)로 자작 **듀얼 3상 인버터 보드**(48 V, 모터 2개, 상전류 ±20 A 센서)를 구동하는 펌웨어.
- 제어 알고리즘: 사용자의 기존 **STM32G474 펌웨어**(`<G474>`)의 Control·Algorithm 계층을 옮긴다. 홀 센서(저속) + EEMF Luenberger observer/PLL(고속), 엔코더 없음.
- Platform(하드웨어) 계층은 C2000 driverlib으로 새로 쓴다. TI 듀얼 모터 예제(`dual_mc_with_cnn_f28p55x`)는 **핀 배치·HAL 작성법 참고용**이다(엔코더 기반이라 제어 코드는 쓰지 않음).
- 사용자(전완)는 **TI C2000을 처음 쓴다.** STM32G474로 모터 드라이브·FSBB 컨버터 펌웨어를 써 본 경험이 있다. TI 용어는 STM32 대응 개념으로 풀어 설명한다 (`docs/06_ti_c2000_reference.md`).

## 세션 시작 시 읽는 순서

1. `AGENTS.md` (이 파일)
2. `README.md` — 문서 목록, 출처 태그, 현재 상태
3. `docs/90_open_questions.md` — 아직 정하지 않은 것
4. 작업 주제 문서. 하드웨어를 건드리는 코드(PWM·ADC·CMPSS·GPIO)는 **반드시** `docs/02_pin_map.md`, `docs/03_sensing_scaling.md`, `docs/04_protection_and_safety.md`를 먼저 읽는다.

## 작업 규칙

- 응답은 한국어. 부품명·신호명·레지스터명·driverlib 함수명은 원문 그대로.
- **사실을 지어내지 않는다.** 핀·채널·스케일·문턱값에는 출처 태그를 단다(`README.md` 표). 출처가 없으면 `(추정)` 또는 `(확인 필요)`로 쓰고 사용자에게 묻는다. 특히 레지스터 비트·mux 번호·클럭 분주는 driverlib 헤더나 TRM으로 확인한 뒤 쓴다 (TI 예제에도 mux 번호 오류가 있었다 → `docs/04` §2).
- **하드웨어는 이미 만들어졌다** (2026-12-18 납땜 완료). 핀 배치는 바꿀 수 없다고 전제한다. 바꾸려면 점퍼선 작업이 필요하므로 사용자에게 먼저 묻는다.
- `input/`(하드웨어 자료 사본)은 **읽기 전용 참고**다. 이 프로젝트에서 하드웨어 사실이 바뀌면(예: 실장 값 변경) 하드웨어 원본에도 반영할지 사용자에게 묻는다.
- 결정 기록 방식: 사용자가 확정한 것은 해당 문서에 `[U-날짜]`로 적고 `docs/90_open_questions.md`에서 지운다. Claude의 계산·의견은 `[C]`.
- **안전 우선**: PWM을 실제 게이트에 내보내는 코드를 처음 돌릴 때는 `docs/07_bringup_plan.md`의 단계를 따른다 (48 V 없이 → 저전압·전류 제한 PSU → 정격). 보호 기능(트립존·과전류·과전압)을 끈 상태로 전력단을 구동하는 코드를 제안하지 않는다.

## 코드 규칙 (G474 펌웨어 규칙을 이어받음)

- 계층: Algorithm / Control / App / Platform / Config. **Control·Algorithm은 driverlib·레지스터를 직접 호출하지 않는다.** 하드웨어 의존은 Platform에만 둔다 [G474 `AGENTS.md` §4].
- 숫자: `float` + SI 단위 기본. 단위 접미사(`_rad`, `_rad_s`, `_hz`, `_ns`, `_a`, `_v`) [G474 `AGENTS.md` §5–6].
- 이름: 파일 `lower_snake_case.c/.h`, 타입 `lower_snake_case_t`, 공개 함수 `<module>_<verb>()`, 매크로·enum `UPPER_SNAKE_CASE`.
- 주석: Doxygen `/** */`, 설명은 한국어, 명령(`@brief` 등)은 영어. 작성자·날짜·변경 이력 주석은 쓰지 않는다(git이 기록). 파일은 UTF-8, 마지막 줄바꿈.
- **모터 2개 = 객체 2벌**: 모터별 상태·설정을 구조체 인스턴스로 두고, 같은 코드를 두 인스턴스에 돌린다. 모터1/모터2 차이(ePWM 베이스, ADC 결과 레지스터, CMPSS, 홀 GPIO)는 Platform 설정 표 한 곳에 모은다.
- **C28x 주의** (`docs/05_g474_port_plan.md` §3):
  - `char`/`uint8_t`가 16비트다. `sizeof`는 16비트 워드 단위. 바이트 직렬화·CANopenNode 버퍼·`memcpy` 길이 계산을 그대로 옮기지 않는다.
  - `int`는 16비트다. 루프 카운터·곱셈 오버플로에 주의하고 `int32_t`/`uint32_t`를 명시한다.
  - `float`는 32비트(FPU32), `double`은 컴파일러 옵션에 따라 다르다 → 제어 코드는 `float`와 `f` 접미사 상수만 쓴다.
  - 공유 변수(ISR ↔ 백그라운드)는 `volatile`, 32비트 이상은 원자성 확인.
- ISR은 짧게. fast loop(ADC 완료 인터럽트)에서는 App 진입점 하나만 부른다. 다중 주기 스케줄은 스케줄러 계층에서 보이게 둔다.
- SysConfig를 쓰면 생성 파일은 손으로 고치지 않는다. `.syscfg`를 버전 관리한다.

## 경로

이 표 한 곳에만 절대 경로를 둔다. 다른 문서는 아래 **이름**(`<C2000WARE>` 등)이나 이 프로젝트 기준 상대 경로로 쓴다. PC가 바뀌면 이 표만 고친다.

| 이름 | 항목 | 경로 |
|---|---|---|
| `<FW>` | 이 펌웨어 프로젝트 | `C:\Users\lupi1\workspace_ccstheia\F28P55X_Dual_Inverter_FW` (CCS 작업 공간 `C:\Users\lupi1\workspace_ccstheia`) |
| `<CCS>` | Code Composer Studio 21.1 | `C:\ti\ccs2110` |
| `<C2000WARE>` | C2000Ware 26.02 | `C:\ti\c2000\C2000Ware_26_02_00_00` (driverlib: `driverlib\f28p55x\driverlib\`, 예제: `driverlib\f28p55x\examples\`) |
| `<MCSDK>` | MotorControl SDK 6.00 | `C:\ti\c2000\C2000Ware_MotorControl_SDK_6_00_00_00` |
| `<TI_DUAL_EX>` | TI 듀얼 모터 예제 | `<MCSDK>\solutions\edge_ai_fault_detection_with_mc\dual_mc_with_cnn_f28p55x` |
| `<G474>` | G474 펌웨어 (참고) | `C:\Users\lupi1\Documents\STM32CubeIDE\G474RE_DNC_motor_control` — **항상 가장 최신 로컬 작업본**. git 커밋이 아니라 이 폴더를 기준으로 본다. STM32CubeIDE 작업 폴더는 `C:\Users\lupi1\Documents\STM32CubeIDE\` |
| `input/` | 하드웨어 자료 사본 | 이 프로젝트 안 (아래) |

### `input/` — 하드웨어 자료 사본 (읽기 전용, 2026-12-18 복사)

원본은 하드웨어 설계 PC의 Altium 프로젝트 폴더다. 여기 사본은 고치지 않는다. 하드웨어 사실이 바뀌면 사용자에게 알리고 원본 쪽 반영 여부를 묻는다.

| 폴더 | 내용 |
|---|---|
| `input/board/F28P55X_Dual_Inverter.pdf` | 우리 보드 회로도 (2026-12-18 출력, as-built R32 180 kΩ·R38 8.06 kΩ 반영) |
| `input/board/hw_docs/` | 하드웨어 설계 KB 문서 전체 사본 (`[HW-nn]` 태그가 가리키는 곳) |
| `input/launchpad/` | LaunchPad 핀맵 카드 SPAZ056, LaunchPad 회로도 SPRR499, SysConfig 보드 정의 `LAUNCHXL_F28P55X.syscfg.json` |
| `input/datasheets/` | ACS725, UCC27302A, LM3940, TLV906x, SN74AC17, TC4420, ISC019N08NM7, CSD19534KCS(파일명 SCD19534KCS) |
| `input/cheap_inverter/Cheap_Inverter.pdf` | G474 펌웨어가 돌던 이전 보드 회로도 (홀 입력 회로가 같음) |

- `input/board/hw_docs/` 안의 문서는 원본 폴더 구조 기준으로 경로를 적었다: 그 안의 `source/datasheets/` → `input/datasheets/`, `source/ti/` → `input/launchpad/`, `source/cheap_inverter/` → `input/cheap_inverter/`, `F28P55X_Dual_Inverter.pdf` → `input/board/`로 읽는다. 원본에만 있고 사본이 없는 파일(PcbDoc, 거버, 다른 데이터시트)도 있다.

- `C:\ti\` 아래 SDK 파일은 수정하지 않는다. 예제를 쓸 때는 CCS에서 import(복사)한 사본을 고친다.
