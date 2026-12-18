# 05. G474 펌웨어 이식 계획

> 원본: `<G474>` (항상 최신 로컬 작업본, `AGENTS.md` 경로 표). 아래 표의 값은 하드웨어 KB 작성 때 커밋 47d8804(2026-10-27)에서 읽은 것이다 [HW-05] → 이식할 때 `<G474>`의 현재 파일로 다시 확인한다.
> 이식 판단은 `[C]`이다. 방향은 "Control·Algorithm은 그대로, Platform만 새로" [U-2026-11-30].

## 1. G474 펌웨어 요약 (모터 1개, STM32G474RE 170 MHz)

| 항목 | 값 | 출처 |
|---|---|---|
| 폴더 | `Core/Algorithm`(filter, pi_controller, rate_limiter, svpwm, transform), `Core/Control`(foc, hall_decoder, hall_estimator, motor_control, speed_controller), `Core/App`(app, canopen_service, drive_command, fault_manager, drive_parameter_manager …), `Core/Platform`(pwm/adc/hall/cordic/fdcan/flash_storage/cycle_counter 드라이버, current_sensor, voltage_sensor), `Core/Config`, `Core/Common`, `Core/Communication/object_dictionary`, `Core/ThirdParty/CANopenNode` | 하드웨어 PC의 옛 사본(2026-09-18) 기준. 센서리스 파일 등 이후 추가분은 `<G474>`에서 확인 |
| 계층 규칙 | Control·Algorithm은 HAL 직접 호출 금지, 하드웨어 의존은 Platform에만 | [G474 `AGENTS.md` §4] |
| 숫자 | `float` + SI, Q31은 CORDIC 경계에만 | [G474 `AGENTS.md` §5] |
| PWM | HRTIM, up-down, **40 kHz**, 데드타임 약 0.74 µs (추정) | [HW-05 §1] |
| fast loop | ADC injected 완료 인터럽트, 25 µs 주기, 약 3700 cycles 사용 | [G474 `docs/real_time_execution_budget.md`] |
| 속도 루프 | SysTick 1 kHz | [G474 `docs/development_process.md:966`] |
| 센서리스 | EEMF Luenberger observer (ωn = 2π·400 rad/s, ζ = 1), PLL (ωn = 2π·25 rad/s, ζ = 0.707), lock 검출, 홀↔센서리스 선택기(각도·속도 오차 히스테리시스), PLL reseed | [G474 `Core/Config/sensorless_config.c`] |
| 홀 | TIM2 홀 인터페이스 모드 (PA0/1/2) | [HW-05 §1] |
| 보호 | SW 상전류 trip 9.5 A, DC 과전압 trip 58 V / 해제 54 V | [G474 `main.c:57–60`] |
| 통신 | FDCAN2 + CANopenNode (CiA 402) | [G474 `docs/canopen_cia402.md`] |
| 파라미터 | Flash에 바이트 직렬화 레코드 | [G474 `Core/Config/drive_parameters.c`] |

## 2. Platform 대응표

| G474 Platform | F28P55x | 메모 |
|---|---|---|
| `pwm_driver` (HRTIM) | ePWM 3모듈/모터 (M1 EPWM1/2/6, M2 EPWM7/4/5), 데드밴드, 트립존, SOCA | `02` §1. 모터 인스턴스별 ePWM 베이스 표 |
| `adc_driver` (injected) | ADC SOC + ADCINT, PPB(오프셋) | `02` §2. 두 모터가 ADC 모듈을 공유 |
| `current_sensor`, `voltage_sensor` | 같은 역할, 스케일만 변경 | `03` |
| `hall_driver` (TIM2 홀 모드) | **대응 주변장치 없음** — eCAP 2개뿐 | 방식 미정 → `90` |
| `cordic_driver` | TMU 명령 (`__sin`, `__cos`, `__atan2` 등 컴파일러 내장, `--tmu_support`) (확인 필요) | Q31 경계가 사라짐 → `float` 그대로 |
| `fdcan_driver`, `canopen_fdcan_adapter` | **MCANA** (GPIO4 = `GPIO_4_MCANA_TX`, GPIO5 = `GPIO_5_MCANA_RX` [DL `pin_map.h`]) → S4로 LaunchPad 트랜시버·J14 | CAN-FD 지원 모듈. 비트 타이밍·메시지 RAM 구조가 FDCAN과 다름 |
| `flash_storage_driver` | C2000 Flash API (`<C2000WARE>\libraries\flash_api\f28p55x`) | 섹터 크기·ECC·쓰기 단위가 다름 |
| `cycle_counter_driver` | CPU Timer 또는 ERAD 카운터 (확인 필요) | 실행 시간 측정 |
| 인스턴스 (`main.c`의 static 객체) | 모터 2벌 | 설정 표 하나 + 인스턴스 2개 |
| 디버그 출력 USART3 | 없음 (UART 회로 안 만듦). 필요하면 XDS110 가상 COM(GPIO28/29) | [HW-08 R24] |

## 3. C28x에서 깨지기 쉬운 것

1. **16비트 `char`** [HW-08 R16]: `uint8_t`도 16비트, `sizeof`는 16비트 워드 단위. 바이트 직렬화(`drive_parameters.c`), `memcmp`/`memcpy` 길이, CRC, CANopenNode OD·SDO 버퍼 처리 확인. CANopenNode를 C28x에서 쓴 사례·포팅 방식은 (확인 필요).
2. **16비트 `int`**: `int` 곱셈·시프트 오버플로, printf 형식 지정자.
3. 정렬: 32비트 변수는 짝수 주소 정렬 → 구조체 크기·패딩이 G474와 다름. 구조체를 통째로 Flash/CAN에 쓰지 않는다.
4. 인터럽트: PIE 그룹·ACK 구조(`Interrupt_clearACKGroup`). HAL 콜백 구조와 다름 → `06`.
5. **샘플 주기 변경**: PWM 40 → 20 kHz [U-2026-11-30]. 이산화된 관측기·PLL·필터·PI 계수가 Ts를 상수로 품고 있으면 다시 계산. 설정을 ωn·ζ 같은 연속 파라미터 + Ts로 두고 초기화 때 계산하게 했는지 확인 [C].

## 4. CPU 시간

- 20 kHz → 주기 50 µs = **7500 cycles @150 MHz**. 이 안에 **모터 2개**의 FOC + 관측기 + 보호가 들어가야 한다.
- G474는 모터 1개에 약 3700 cycles @170 MHz(CORDIC 하드웨어 사용) [HW-08 R15]. C28x + FPU32 + TMU에서 몇 cycles가 될지는 측정해야 안다 → 2개면 빠듯할 수 있음.
- 선택지 [HW-05 §3]: (a) 한 모터 또는 관측기를 CLA로 (C2000Ware `driverlib/f28p55x/examples/cla/`에 ADC just-in-time·CPU offloading 예제), (b) 컴파일 최적화(`-O2`, `--fp_mode=relaxed`, TMU), (c) 두 모터 ISR을 반 주기 엇갈리게 배치.
- 첫 작업으로 **모터 1개 fast loop를 C28x에서 측정**하고 결정한다 → `07` 3단계.

## 5. 이식 순서 (G474 개발 순서를 따름) [C]

```
CCS 프로젝트 골격 (driverlib, 링커, 클럭)
→ GPIO/LED, 디버그 GPIO 토글
→ PWM 드라이버 (모터1, 데드밴드, 트립존) → 모터2
→ ADC 동기 샘플링 → 센서 환산·영점 보정
→ 홀 입력
→ Algorithm 계층 이식 (transform, svpwm, PI, filter) + 단위 테스트 값 비교
→ 오픈루프 전압 인가 → 보호(fault_manager)
→ 전류 루프 (모터1) → 실행 시간 측정 → 모터2
→ 속도 루프 → 센서리스 관측기·PLL → 홀↔센서리스 전환
→ CANopen, Flash 파라미터
```

## 6. 1차 이식 결과 (2026-12-18) [C]

빌드만 확인했다 (CCS headless, 4개 구성 0 오류·0 경고). **실기 동작은 확인 전**이다.

### 6.1 그대로 옮긴 것

- `Core/Algorithm`, `Core/Control` 전체. 줄바꿈만 LF로 바꿨다. C28x 차이는 `Core/Common/c28x_compat.h`(`--preinclude`)로 흡수: `uint8_t` = 16비트 별칭(driverlib `hw_types.h`와 같음), `UINT8_MAX`, `__DMB()` = compiler barrier.
- `Core/Platform/current_sensor`, `voltage_sensor`: `__atomic_compare_exchange_n`(GCC 내장) 한 곳만 인터럽트 잠금으로 바꿨다.

### 6.2 바꾼 것

| 곳 | 변경 | 이유 |
|---|---|---|
| `Config/sensorless_config.c` | Ts 25 µs → **50 µs**. gain(연속시간 설계값)은 그대로 | 20 kHz [U-2026-11-30]. current_gain·Ts = 0.23으로 여유 있음 (확인 필요 — 수렴 실측) |
| `Config/drive_parameters.c` | 전류 PI 대역 2π·1000 → **2π·500 rad/s** (kp d 0.4634 / q 0.4886, ki 185.35, kaw 그대로) | sampling 지연 두 배 |
| `App/drive_debug_observer` | 전역 1개 → **모터별 instance** (`app_config_t.debug_observer`) | 모터 2벌 |
| `App/drive_debug_command_source` | 전역 1개 → 모터별 instance. **fault clear 요청**, **open-loop 시험 mode** 추가 | 디버거에서 모터별 조작, `07` 2–3단계 |
| `App/app` | `APP_DRIVE_STATE_OPEN_LOOP_RUNNING`, `app_drive_start/stop_open_loop()` 추가 | 전압 0 V = 세 상 50 % duty 시험 (`07` §2) |
| `App/fault_manager` | `FAULT_MANAGER_FAULT_HARDWARE_OVERCURRENT`(bit 15), `fault_manager_update_hardware_trip_fast()` | CMPSS trip을 fault로 latch. trip이 남아 있으면 fault clear가 막힌다 |
| `Config/drive_parameters.c` | Flash 레코드 직렬화 코드는 남겨 두었지만 **쓰지 않는다** | 16비트 `uint8_t`라 바이트 형식이 G474와 다름 (Q12) |

### 6.3 Platform 구현 (새로 씀)

| 모듈 | 구현 |
|---|---|
| `pwm_driver` | 상마다 ePWM 1개, up-down 3750 count(TBCLK = 150 MHz 가정, Q4), AQ: CTR < CMPA 동안 A High, CMPA는 CTR = 0에서 shadow load. Deadband AHC **750 ns** [C]. 출력 차단 = TZ OST(A·B Low). **초기 상태 = software OST**, 그 뒤 GPIO mux를 ePWM으로. 모터별 CMPSS 2개 → X-BAR TRIP4(M1)/TRIP5(M2) → DCAH → DCAEVT1 → OST. CMPSS 문턱 ±**10 A**(2048 ± 819 count). 디버거 정지: emulation FREE_RUN + TZ6(CBC6) trip [TI-EX] (Q6). Sync: EPWM1 CTR = 0 → 나머지 5개, M2 carrier **180°** (TBPHS = TBPRD − 2, count down) (Q5) |
| `adc_driver` | ADC A–D 공통: 내부 3.3 V reference, ADCCLK 75 MHz. M1 = SOC0 / EPWM1 SOCA / ADCINT1, M2 = SOC1 / EPWM7 SOCA / ADCINT2. S/H **30 cycle(200 ns)** [C]. 네 모듈의 flag를 모두 확인 후 읽음 |
| `hall_driver` | Q3 (a): ADC ISR(20 kHz)에서 GPIO 3개 sampling, edge 간격 = sample 수(분해능 50 µs), timeout 0.1 s. GPIO 6-sample qualification(2 µs) |
| `cordic_driver` | TMU `__sinpuf32`/`__cospuf32`(+ `__fracf32`). `--fp_mode=relaxed`로 libm `sinf`/`atan2f`/나눗셈도 TMU를 쓴다 |
| `cycle_counter_driver` | CPU Timer2 free-running (뒤집어서 증가 값) |
| `board_config` | 모터1/2의 ePWM·ADC·CMPSS·홀·debug GPIO 표 (`02`), 센서 환산 (`03`) |

### 6.4 실행 구조

- M1 ADC ISR = `INT_ADCA1`(PIE 1.1), M2 = `INT_ADCA2`(PIE 10.2). ISR 안: debug GPIO High(M1 GPIO20 / M2 GPIO21) → 홀 sampling → App fast loop 하나 → flag 정리 → Low. 실행 시간은 `motorN.isr_cycles(_max)`, 3750 cycle(25 µs) 초과는 `isr_deadline_miss_count`.
- 1 kHz scheduler = CPU Timer1(INT13). 진입 후 `IER = INT1 | INT10`, `EINT`로 ADC ISR이 선점할 수 있게 했다.
- 컴파일 옵션: `-O2`, `--fp_mode=relaxed`, `--c11`, `--preinclude=Core/Common/c28x_compat.h`. 스택 0x800 word를 RAMLS7에 둠(초기화 경로 최대 약 750 word, 함수별 frame 크기에서 추정).
- 아직 없는 것: CANopen(Q11), Flash 파라미터(Q12), 펌웨어 초퍼(Q9), CLA(Q10), 보정된 offset으로 CMPSS DAC 다시 맞추기(`04` §3), hot path RAM 배치(FLASH 빌드에서 ISR이 Flash에서 돈다 → 시간 측정 후 결정).
