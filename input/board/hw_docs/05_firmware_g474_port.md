# 05. 기존 G474 펌웨어와 F28P55x 이식

> 원본: github.com/LuPi13/G474RE_DNC_motor_control, 커밋 47d8804 (2026-10-27). 태그 `[G474-파일:줄]`.
> 이 문서의 이식 판단은 `[C]`(Claude 의견)이다.

## 1. 기존 펌웨어 요약 (STM32G474RE, 모터 1개)

| 항목 | 값 | 출처 |
|---|---|---|
| 구조 | Algorithm / Control / App / Platform / Config 계층. **Control·Algorithm은 HAL 직접 호출 금지**, 하드웨어 의존은 Platform에만 | [G474 `AGENTS.md` §4] |
| 숫자 표현 | `float` + SI 단위 기본, Q31은 CORDIC 경계에만 | [G474 `AGENTS.md` §5] |
| PWM | HRTIM Timer C/D/F, up-down, 주기 34000 → **40 kHz** [C 계산: 170 MHz×16/(2×34000)] | [G474 `.ioc`] |
| 데드타임 | Rising/Falling 500, 데드타임 프리스케일러 MUL4 → 약 0.74 µs (추정 [C]) | [G474 `.ioc`] |
| fast loop | 40 kHz ADC injected 완료 인터럽트에서 FOC 실행, 주기 25 µs | [G474 `docs/real_time_execution_budget.md`] |
| 실행 시간 | hard deadline 4250 cycles(25 µs @170 MHz), 목표 ≤3950 cycles. 기준선 약 3714 / 3385 cycles | 같은 문서 :23–86 |
| 속도 루프 | SysTick 1 kHz | [G474 `docs/development_process.md:966`] |
| 전류 센싱 | ACS725LLCTR-20AB-T ×3, 66 mV/A, 3상을 ADC2/ADC3/ADC1에 나눠 동시 변환, ACS725 출력 – MCU 사이 47 Ω + 1 nF | [G474 `Core/Src/main.c:440–490`], `development_process.md:831` |
| DC 링크 센싱 | ADC1 ch6, 차동 입력, 0.06448 V/count, offset 2048 | [G474 `main.c:500`, `.ioc`] |
| 홀 | PA0/PA1/PA2 → TIM2 (홀 인터페이스), 170 MHz, 프리스케일러 16 | [G474 `main.c:345–365`, `development_process.md:407`] |
| 센서리스 | EEMF Luenberger observer (ωn = 2π·400 rad/s, ζ = 1), PLL (ωn = 2π·25 rad/s, ζ = 0.707), lock 검출, 홀↔센서리스 선택기(각도오차·속도오차 히스테리시스), PLL reseed | [G474 `Core/Config/sensorless_config.c`] |
| 보호 | SW 상전류 trip 9.5 A, DC 과전압 trip 58 V / 해제 54 V | [G474 `main.c:57–60`] |
| 통신 | FDCAN2 + CANopenNode (CiA 402), USART3 | [G474 `.ioc`, `docs/canopen_cia402.md`] |
| 파라미터 저장 | Flash에 바이트 직렬화 레코드 | [G474 `Core/Config/drive_parameters.c`] |

## 2. 이식 방향 [C]

TI 듀얼 예제는 **엔코더 기반**이라 제어 알고리즘은 쓸 수 없다. 대신 다음을 가져온다.
- **핀 배치**(04 문서): PWM·ADC 동시 샘플링 배분이 이미 두 모터용으로 짜여 있다.
- **HAL 코드 패턴**: ePWM·ADC SOC·CMPSS·X-BAR·트립존 설정 방법 (`dual_axis_servo_drive_hal.c`).

제어 알고리즘은 **기존 G474 펌웨어의 Control·Algorithm 계층을 그대로 옮기고 Platform 계층만 C2000용으로 다시 쓴다.** 계층 분리가 돼 있어서 이 방식이 가장 적게 고친다.

| G474 Platform | F28P55x 대응 | 메모 |
|---|---|---|
| `pwm_driver` (HRTIM) | ePWM 3모듈/모터, 데드밴드, 트립존 | 모터1 EPWM1/2/6, 모터2 EPWM7/4/5 |
| `adc_driver` (injected) | ADC SOC + ADCINT, PPB 오프셋 | ePWM SOCA 트리거 |
| `hall_driver` (TIM2 홀 모드) | GPIO → Input X-BAR → eCAP 또는 GPIO 인터럽트 + CPU 타이머 | F28P55x eCAP 개수 (확인 필요) |
| `cordic_driver` | TMU (sin/cos/atan 명령) | Q31 경계가 없어질 수 있음 |
| `fdcan_driver` | MCAN (CAN-FD) | |
| `flash_storage_driver` | C2000 Flash API (`libraries/flash_api/f28p55x`) | |
| `cycle_counter_driver` | CPU 타이머 또는 `__builtin` 사이클 카운터 (확인 필요) | |
| 인스턴스 | `main.c`의 `static` 객체들 (모터 1개분) | 모터 2개면 객체를 2벌로. 구조상 가능 |

## 3. 이식 시 주의점 [C]

1. **실행 시간** (PWM 20 kHz로 결정 [U-2026-11-30] — 그래도 CLA 분담 권장): G474에서 모터 1개에 25 µs 중 약 22 µs를 쓴다. F28P55x(150 MHz C28x)에서 모터 2개를 같은 40 kHz로 돌리면 CPU만으로는 부족할 가능성이 크다. 선택지: (a) 모터 하나 또는 FOC 일부를 CLA로, (b) 루프를 20 kHz로, (c) C28x용 최적화(TMU, 인라인). → 08 R15, 90 F1.
2. **C28x는 `char`가 16비트**다(바이트 주소 단위 없음). `uint8_t` 배열로 하는 바이트 직렬화(`drive_parameters.c`), `memcmp` 크기 계산, CANopenNode의 OD·SDO 버퍼가 그대로는 안 맞는다. → 08 R16.
3. DC 링크를 G474처럼 **차동 ADC**로 재지 않는다고 보고 단상(single-ended) 분압으로 설계한다. F28P55x ADC 차동 지원 여부는 (확인 필요).
4. 상전류 3개를 **서로 다른 ADC**로 동시에 변환하는 구조는 G474와 같다 — TI 예제 배치가 이미 그렇게 돼 있다.
