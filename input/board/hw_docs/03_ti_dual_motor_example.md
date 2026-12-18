# 03. TI 듀얼 모터 예제 분석

## 1. 어떤 예제가 있나 (MotorControl SDK 6.00, F28P55x)

| 예제 (`solutions/…`) | 모터 수 | 제어 | 하드웨어 | 출처 |
|---|---|---|---|---|
| **`edge_ai_fault_detection_with_mc/dual_mc_with_cnn_f28p55x`** | **2** | 엔코더(eQEP) 기반 sensored FOC, FCL, CLA. + CNN 고장진단 | LAUNCHXL-F28P55X + **BOOSTXL-3PHGANINV ×2** | [TI-SDK], [TI-AN] §5 |
| `sensorless_motor_control_syscfg/f28p55x` | 1 (site 1에 motor1만 정의) | 센서리스 FOC (SysConfig 기반 범용 랩) | BOOSTXL-DRV8323RH, DRV8329AEVM 설정 제공 | [TI-SDK] `c2000.syscfg`, `.meta/sysconfig_settings/F28P55x/` |
| `tidm_02017_2w_traction_inverter/f28p55x` | 1 | 견인 인버터 | controlCARD + TIDM-02017 (LaunchPad 아님) | [TI-SDK], [TI-WEB] |
| `edge_ai_fan_imbalance_with_mc/f28p55x` | 1 | 팬 불균형 AI | (확인 안 함) | [TI-SDK] |

- 사용자가 들은 "TI 공식 듀얼 인버터 예제"는 위 첫 줄의 예제로 본다. 원래 TI의 듀얼 축 레퍼런스 디자인은 **TIDM-02007**(F28379D·F280049C + BOOSTXL-3PHGANINV ×2)이고, MCSDK 5.02에서 같은 코드를 F28P55x LaunchPad로 옮겼다("Port sensored FOC SDK code for F28P55x LaunchPad (PGAs) + Dual GaN BPs") [TI-WEB 릴리스 노트 5.02].
- SDK 6.00에는 `boostxl_3phganinv` 폴더가 없고, F28P55x 듀얼 코드는 이 CNN 예제 안에만 있다 [TI-SDK]. 공용 소스 `solutions/common/sensored_foc/`에 `dual_axis_servo_drive_vars_f28p55x.txt`가 남아 있다.
- **센서리스 듀얼 예제는 F28P55x용이 없다.** 가장 가까운 것은 `boostxl_drv8320rs/f28004x/ccs/sensorless_foc/is11_dual_motor_*.projectspec`(F28004x, InstaSPIN) [TI-SDK]. 모터에 엔코더가 없으면 이것을 옮기거나 센서리스 랩을 2채널로 확장해야 한다 [C] → 90 A2.

## 2. 듀얼 예제 하드웨어 셋업 [TI-AN] §5.2

- LAUNCHXL-F28P55X ×1, BOOSTXL-3PHGANINV ×2, HVPMSMMTR(EMJ-04APA22) 모터 ×2, EVAL-ADXL355-PMDZ 진동센서 ×2
- **LaunchPad 필수 개조**
  - R18, R27, R84, R23, R109, R14, R26, R87 → **51 Ω**로 교체
  - C26, C32, C78, C28, C40, C75, C38, C107 → **1 nF** 실장
  - (8채널 = ADC 입력 RC 필터로 추정 — 직렬 0 Ω 자리와 병렬 C 패드 [TI-UG] §2.1.1.9. 어느 채널인지는 LaunchPad 회로도로 확인 필요)
  - S6(PGA Select) → 왼쪽 BP, S5(QEP Select) → 아래 J13
- 모터 상 연결: Phase A 빨강, B 파랑/검정, C 흰색. 엔코더는 LaunchPad J12/J13에 직접 연결 (5 V 전원).

## 3. 펌웨어 핵심 설정

| 항목 | 값 | 출처 [TI-EX] |
|---|---|---|
| 빌드 변형 | `LPVER_RELEASE` (다른 변형 `LPVER_TEST039`는 핀이 다름) | `ccs/*.projectspec`, `include/dual_axis_servo_drive_user.h:74` |
| SYSCLK | 150 MHz (20 MHz 수정 × 30 / 4) | `c2000ware/device_support/f28p55x/common/include/device.h:284–299` |
| PWM 주파수 | 10 kHz (두 모터 공통 `DM_PWM_FREQUENCY`) | `user.h:66` |
| 샘플링 | `SINGLE_SAMPLING` (PWM 주기당 1회) | `settings.h` |
| 데드타임 | `EPWM_DB_DELAY_RISE/FALL = 60` 카운트, 주석 "60 × 10 ns = 0.6 µs, EPWMCLK = 100 MHz" | `hal.h:93–98` (클럭 주석 검증 필요 → 08 R8) |
| 전류 센싱 모드 | `LEM_CURRENT_SENSE` **만 지원** (다른 값이면 `#error`) — 상전류를 1.65 V 중심 양방향 아날로그로 받는 방식 | `settings.h:140–150` |
| 전류 스케일 | 0–3.3 V ↔ ±16.5 A (`BASE_CURRENT 16.5`, `MAXIMUM_SCALE_CURRENT 33.0`) → **0.1 V/A** | `user.h:498–530` |
| 전압 스케일 | ADC 풀스케일 3.3 V ↔ 81.5 V (`BASE_VOLTAGE = 81.499 / √3 = 47.05`) → 분압비 약 1/24.7 [C] | `user.h:494–498` |
| DC 링크 범위 | `VDCBUS_MAX 65 V`, `VDCBUS_MIN 10 V`, `MAXIMUM_VOLTAGE 36 V` | `user.h` |
| 모터 최대 전류 | `MAXIMUM_CURRENT 5.0 A` | `user.h` |
| 위치 센서 | eQEP 증분 엔코더만 (`QEP_POS_ENCODER`), 모터1 = eQEP1(J12), 모터2 = eQEP3(J13) | `settings.h`, `hal.c HAL_setupGPIOs` |
| 예제 모터 | ESTUN EMJ-04APB22: Rs 2.35 Ω, Ls 8.4 mH, 8극, 2500 라인 | `user.h:449–466` |
| ADC 레퍼런스 | 내부 3.3 V | `hal.c:567–571` |
| PGA | `HAL_setupPGAs()`가 정의돼 있지만 **호출되지 않음** → 전류는 PGA를 거치지 않고 ADC 핀으로 직접 | `hal.c:1111` (호출부 없음, grep 확인) |

> BOOSTXL-3PHGANINV의 전류 경로는 5 mΩ 인라인 shunt + 증폭기 [TI-WEB]. 0.1 V/A = 5 mΩ × 이득 20이므로 INA240A1(이득 20)과 맞는다 [C] — 실제 부품은 BOOSTXL 회로도로 확인 필요.

## 4. 보호 기능

| 보호 | 모터1 | 모터2 | 출처 [TI-EX] |
|---|---|---|---|
| 게이트 드라이버 fault 입력 | GPIO22 (J4.34), 패드 반전, X-BAR INPUT1 | GPIO62 (J8.74), 패드 반전, X-BAR INPUT2 | `user.h` `M*_nFAULT_GPIO`, `hal.c:1207–1279` |
| 게이트 enable 출력 | GPIO21 (J2.13) | GPIO20 (J6.53) | `M*_EN_GATE_GPIO` |
| 과전류 비교기(CMPSS) | V상(B3) → CMPSS3, W상(C1) → CMPSS4. U상 없음 | V상(D15) → CMPSS1, W상(A12) → CMPSS2. U상 없음 | `user.h` `M*_V/W_CMPSS_BASE`, `hal.c:872–885` |
| 트립 동작 | CMPSS·fault → ePWM 트립존 OST/DCAEVT1 | 동일 | `hal.h` `EPWM_clearTripZoneFlag` |

## 5. 우리 보드에 주는 의미 [C]

> 갱신 [U-2026-11-30]: 엔코더가 없으므로 이 예제의 제어 코드는 쓰지 않는다. 아래 1·3·5는 핀·하드웨어 측면에서 여전히 유효하고, 제어는 G474 펌웨어 이식(05)으로 간다.

1. **BOOSTXL-3PHGANINV와 같은 신호를 같은 핀에** 내면 예제를 거의 그대로 돌릴 수 있다. 바꿀 것은 `user.h`의 스케일·모터 상수 정도.
2. 전류 센싱은 "상 출력에 직렬로 들어가는 양방향 센서 + 1.65 V 중심 출력"이어야 예제와 맞는다(인라인 shunt + 증폭기, 또는 홀 센서). 하단 shunt 3개 방식은 펌웨어 수정이 필요하다.
3. 게이트 드라이버는 **enable 입력 1개, fault 출력 1개(액티브 로우)** 형태면 예제와 맞는다.
4. 상전압 3개 + DC 링크 전압 분압이 예제에 있다. sensored FOC에는 필수는 아니지만 센서리스로 갈 때 쓸 수 있다.
5. LaunchPad 개조(51 Ω/1 nF)는 우리 보드의 ADC 출력단 RC 필터로 대신할 수 있다 → LaunchPad를 개조하지 않아도 되게 설계.
