# 06. TI C2000 참고 — STM32 경험자 기준

> 개념 설명은 Claude 일반 지식 `[C]`이다 [HW-01]. `<…>` 경로는 `AGENTS.md` 경로 표. 폴더 구성은 하드웨어 PC의 같은 버전 설치에서 확인 (2026-12-18).

## 1. 도구 (STM32 대응)

| TI | 역할 | STM32에서는 |
|---|---|---|
| Code Composer Studio (CCS) 21.1 `<CCS>` | IDE + 컴파일러(C2000 CGT) + 디버거 | STM32CubeIDE |
| C2000Ware 26.02 | driverlib(HAL 비슷), 레지스터 헤더, 예제 | STM32Cube 펌웨어 패키지 |
| MotorControl SDK 6.00 | 모터 제어 라이브러리·레퍼런스 예제 | X-CUBE-MCSDK |
| SysConfig (`*.syscfg`) | 핀·주변장치 GUI 설정 + 코드 생성 | CubeMX `.ioc` |
| XDS110 | LaunchPad 디버그 프로브 | ST-LINK |
| projectspec | CCS로 예제를 가져오는 프로젝트 정의 (`File → Import Projects`) | 프로젝트 템플릿 |

## 2. 주변장치 대응

| C2000 | 하는 일 | STM32 |
|---|---|---|
| ePWM | 모듈 1개 = 레그 1개(A/B). 데드밴드(DB), 트립존(TZ), 디지털 비교(DC), ADC 트리거(SOCA/SOCB) | TIM1/8 채널 + BDTR, HRTIM |
| ADC A–E | 12비트 ADC 5개. 변환 단위 **SOC**마다 채널·트리거·샘플시간(ACQPS) 지정, 결과는 별도 RESULT 레지스터 | ADC + injected |
| PPB | ADC 후처리: 오프셋 빼기, 한계 비교, 이벤트 | ADC offset / AWD |
| CMPSS | 비교기 H/L + 내부 DAC → ePWM 트립 | COMP + DAC |
| X-BAR (Input / ePWM / Output) | 신호 배선반: GPIO·비교기 → 트립·인터럽트·eCAP | EXTI·트리거 매핑 |
| eCAP | 입력 캡처 (F28P55x는 2개 [DL `hw_memmap.h`]) | TIM 입력 캡처 |
| CLB | 프로그래머블 로직 블록 (F28P55x는 CLB1·CLB2 [DL `hw_memmap.h`]) | (없음) |
| CLA | 부동소수점 보조 CPU | (없음) |
| TMU | 삼각함수 가속 명령 | CORDIC |
| PIE | 인터럽트 확장기. 그룹마다 ACK가 필요 | NVIC |
| GPIO mux | 핀 기능 선택 (`GPIO_setPinConfig(GPIO_0_EPWM1_A)`) | Alternate Function |

## 3. 처음 돌리는 순서

1. LaunchPad만 USB로 연결(JP1 꽂음, 보드에서 분리) → CCS에서 XDS110 인식.
2. LED 데모: `<C2000WARE>\driverlib\f28p55x\examples\launchxl_f28p55x\CCS\launchxl_ex1_f28p55x_demo.projectspec` import → 빌드 → 디버그.
3. 빈 프로젝트 골격: `driverlib\f28p55x\examples\empty_projects\` (SysConfig 포함판 `c2000.syscfg`).
   - **이 프로젝트는 이 골격에서 시작했다** [U-2026-12-18] (`empty_driverlib_project.projectspec` import, `.ccsproject`의 origin). 클럭·핀 mux 중 SysConfig로 둘 것은 SysConfig, Platform 드라이버는 driverlib 호출로 직접 쓴다.
   - `empty_driverlib_project.projectspec` (C), `empty_driverlib_project_cpp.projectspec` (C++). 장치 TMS320F28P550SJ9, SysConfig + C2000Ware 사용 [projectspec].
   - 빌드 구성 4개: `CPU1_RAM`, `CPU1_FLASH`, **`CPU1_LAUNCHXL_RAM`**, **`CPU1_LAUNCHXL_FLASH`**. LAUNCHXL 구성은 `_LAUNCHXL_F28P55X`를 정의하고, 디버그 연결 파일로 `TMS320F28P550SJ9_LaunchPad.ccxml`(XDS110)을 쓴다 → **LaunchPad에서는 LAUNCHXL 구성을 고른다** [projectspec].
   - RAM 구성은 다운로드가 빠르지만 전원을 끄거나 리셋하면 프로그램이 사라진다. FLASH 구성은 다시 켜도 실행된다 [C].
   - 컴파일 옵션에 `--float_support=fpu32 --tmu_support=tmu1 --cla_support=cla2`가 이미 들어 있다 [projectspec].
   - CCS 21.1은 Theia 기반 IDE다(`<CCS>\ccs\theia`). 가져오기는 `File → Import Projects`에서 projectspec이 있는 폴더를 고른다. 메뉴 이름은 버전마다 조금 다를 수 있다 (확인 필요).
4. 주변장치별 예제: `driverlib\f28p55x\examples\` 아래 `epwm`, `adc`, `cmpss`, `ecap`, `cla`, `clb`, `mcan`, `flash`, `gpio`, `interrupt`, `timer`, `watchdog`.
5. 실행 중 변수는 CCS **Expressions** 창. TI 모터 예제는 `debug/*_vars.txt`로 변수 목록을 불러온다 [HW-01 §3].

## 4. TI 듀얼 모터 예제에서 가져올 것

경로: `<TI_DUAL_EX>` (엔코더 기반이라 제어 코드는 안 씀 [HW-03 §5]).

| 볼 곳 | 내용 | 출처 |
|---|---|---|
| `include/dual_axis_servo_drive_user.h` | M1_/M2_ 핀·ePWM·ADC·CMPSS 정의, 빌드 변형 `LPVER_RELEASE` | [HW-03 §3], [HW-04] |
| `source/dual_axis_servo_drive_hal.c` `HAL_setupGPIOs()` | GPIO mux 설정 | [HW-04] |
| `source/dual_axis_servo_drive_hal.c:567–571` | ADC 내부 3.3 V 기준 | [HW-03 §3] |
| `source/dual_axis_servo_drive_hal.c:872–885` | CMPSS 입력 mux, DAC, 트립 연결 | [HW-03 §4] |
| `source/dual_axis_servo_drive_hal.c:1207–1279` | fault GPIO → Input X-BAR (우리는 **지움**) | `02` §5 |
| `include/dual_axis_servo_drive_hal.h:93–98` | 데드밴드 60 count | [HW-03 §3] |
| `include/dual_axis_servo_drive_settings.h` | build level(LEVEL1–6) 개념 | [HW-01 §3] |

### 예제의 알려진 문제

| # | 내용 | 출처 |
|---|---|---|
| 1 | CMPSS2 입력 mux를 0으로 설정(주석은 A12). 표상 A12는 mux 1 → **우리 코드에서 바로잡고 데이터시트로 확인** | [HW-08 R34] |
| 2 | 데드밴드·PWM 주기 주석이 "EPWMCLK = 100 MHz"(F28004x 값). F28P55x SYSCLK는 150 MHz → 실제 TBCLK 분주를 확인하고 오실로스코프로 측정 | [HW-08 R8] |
| 3 | ePWM 에뮬레이션 모드 미설정 → 중단점에서 출력 고정 | [HW-08 R32], `04` §5 |
| 4 | `pgaHandle[0]`만 세 번 덮어씀 (`hal.c:173–175`). `HAL_setupPGAs()`가 호출되지 않아 영향 없음 | [HW-08 R14] |
| 5 | 전류 스케일 0.1 V/A(BOOSTXL) → ACS725 66 mV/A로 교체 | [HW-03 §3], `03` |
| 6 | SYSCLK 150 MHz = 20 MHz 수정 × 30 / 4 | [TI-EX `device.h:284–299`] |

## 5. 하드웨어 문서 (LaunchPad)

| 문서 | 위치 |
|---|---|
| LaunchPad 핀맵 카드 SPAZ056 | `input/launchpad/SPAZ056_LAUNCHXL-F28P55X_pinout_map.pdf` |
| LaunchPad 회로도 SPRR499 | `input/launchpad/SPRR499_schematic.pdf` |
| SysConfig 보드 정의 | `input/launchpad/LAUNCHXL_F28P55X.syscfg.json` |
| LaunchPad 사용자 가이드 SPRUJC0A, F28P55x 데이터시트·TRM | ti.com (로컬 사본 없음) — TRM은 레지스터·X-BAR·CMPSS mux 확인에 필요 |
