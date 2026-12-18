# 07. 시운전 순서

> G474 개발 순서(작게 수직으로 쌓기)를 따른다 [G474 `AGENTS.md` §9]. 각 단계의 확인 항목을 통과해야 다음 단계로 간다. 단계 구성과 수치는 `[C]` 제안이다.
> 원칙: 위험한 단계일수록 **전원 쪽에서 먼저 제한**한다 (보조 24 V만 → 전류 제한 PSU 저전압 → 48 V).

## 0. 전원만 (LaunchPad 없이, VBUS 없음, 보조 24 V만)

| 확인 | 기대값 | 출처 |
|---|---|---|
| `+12V_GD` / `+5V` / `+3V3_SNS` | 12 V / 5 V / 3.20–3.40 V | [HW-21 §2], [DS-LM3940] |
| `+3V3_SNS` 실측값 기록 | → 전류 감도 보정 파라미터 | `03` §1 |
| `CHOP_REF` | 약 1.47 V (`+3V3_SNS` × 8.06 / 18.06) | [HW-21 §5-1] |
| ACS725 출력 6개 (무전류) | 약 `+3V3_SNS`/2 | [DS-ACS725] |
| 표시 LED | 12V·5V 켜짐, VBUS 꺼짐, CHOPPING 꺼짐 | [HW-21 §2-1] |

## 1. LaunchPad 단독 (보드에서 분리, USB, JP1 꽂음)

- LED 데모 → 우리 프로젝트 골격(클럭 150 MHz, 링커, driverlib) → 디버그 GPIO 토글(GPIO20/21, `02` §6).
- 아직 PWM 핀을 ePWM으로 바꾸지 않는다.

## 2. 보드 장착, 보조 24 V만 (VBUS 0 V)

LaunchPad 설정: JP1 **제거**, JP5V 꽂음, S6 = BP (`01` §2).

| 확인 | 방법 |
|---|---|
| 리셋·다운로드 중 PWM 12선 Low | 오실로스코프 (드라이버 HI/LI 핀) |
| 20 kHz, 상보, 데드밴드 | 오실로스코프. 데드밴드 실제 시간으로 TBCLK 분주 확인 (`90` Q4) |
| 트립존 소프트웨어 강제 → 12선 모두 Low | |
| 게이트 출력 LO, HO–HS | VBUS 0이라 FET는 켜져도 전류 없음. 부트스트랩 충전 순서 확인 (`04` §6) |
| 모터2 W(GPIO35/37) 정상 출력 | JTAG 겸용 핀 (`02` §1) |
| ADC 영점 6채널 | 2048 근처 (`+3V3_SNS` 편차만큼 이동), 노이즈 수 LSB rms |
| VDC 두 채널 | 약 0 V |
| 홀 | 모터를 손으로 돌려 6상태 순서·결선 확인. 000/111 안 나옴 |
| `CHOP_STAT` | Low |
| 실행 시간 | 디버그 GPIO로 ISR 길이. **모터 1개 FOC cycles 측정** → CLA 여부 결정 (`05` §4) |

## 3. 저전압 버스 (전류 제한 PSU 12–24 V, 모터 연결)

| 확인 | 방법·기준 |
|---|---|
| 오픈루프 작은 전압 벡터 → 상전류 부호·크기 | 클램프 미터와 비교. 양(+) = 브리지 → 모터 (`03` §1) |
| VDC 환산 | PSU 표시와 비교 (0.019116 V/count) |
| **CMPSS 트립** | 일부러 낮은 문턱(예: 3 A)으로 두고 전압을 올려 트립 확인. 모터별로 다른 모터에 영향 없는지 |
| U상 소프트웨어 트립 | 같은 방법 |
| 전류 루프 (M1 → M2) | 작은 iq 지령, 계단 응답 |
| 홀 각도 오프셋 | G474 값에서 출발, 재측정 |

## 4. 제동 초퍼 (모터 없이, 10 Ω 저항 연결)

| 확인 | 기준 |
|---|---|
| PSU를 천천히 올림 → `CHOP_STAT`·CHOPPING LED 켜짐 | 약 54.7 V (펌웨어 VDC 값으로 기록) |
| 내림 → 꺼짐 | 약 52.0 V |
| `CHOP_REQ` 수동 PWM | 24 V에서 시험(10 Ω → 2.4 A, 58 W) |

주의: PSU OVP ≥ 57 V, 전해 63 V. 저항은 54.7 V에서 약 300 W(정격) → 오래 켜 두지 않는다 (`04` §4).

## 5. 48 V, 속도 루프, 센서리스

- 홀 기반 속도 루프 → 300–3000 rpm (G474 검증 범위).
- EEMF 관측기·PLL → 홀↔센서리스 전환 확인.
- 다이나모(한 모터 구동, 다른 모터 부하) → 회생 시 초퍼 동작.
- **열**: 저측 FET, 전해, 제동 저항 — 열화상·열전대 [HW-08 R57 (7)]. 전해 리플 정격이 부족할 수 있음 [HW-08 R49] → 온도 보며 전류를 올린다.
- 저측 FET VGS: 상측 턴온 때 1.5 V를 넘으면 C5(G–S C) 실장 [HW-08 R60 (5)].

## 6. 펌웨어로 시험하는 법 (1차 코드 기준) [C]

빌드 구성은 **`CPU1_LAUNCHXL_RAM`** (RAM에서 실행, 다운로드 빠름). CCS Expressions 창에 `motor1`, `motor2`를 넣어 본다. 코드 구조는 `05` §6.

### 6.1 부팅 직후 기대 상태 (1–2단계)

| 볼 것 | 기대값 |
|---|---|
| `main_init_error_code` | 0 (0이 아니면 백의 자리 = 모터, 나머지 = 실패한 초기화 순서. `main.c` 참고) |
| `motorN.app.drive_state` | 약 0.1 s 뒤 `APP_DRIVE_STATE_READY`(2). 무전류 offset 보정이 끝난 상태 |
| `motorN.current_sensor.offset_counts` | 각 상 2048 근처 (1536–2560 밖이면 보정 실패 → FAULTED) |
| `motorN.pwm_driver.is_enabled` | false. PWM 12선 모두 Low (scope) |
| `motorN.debug_observer.snapshot` | 1 kHz 갱신: `i_a_a`… ≈ 0 A, `v_dc_v` ≈ 0 V(VBUS 없음) |
| `motorN.hall_driver.feedback_buffer[...]` | 손으로 돌리면 `hall_state`가 6상태를 돈다 (0·7 없음) |
| `motorN.isr_cycles_max` | **모터 1개 FOC 시간** (`05` §4). 3750 cycle 넘으면 `isr_deadline_miss_count` 증가 |
| GPIO20/21 (LED4/5) | M1/M2 ISR 길이. 두 펄스가 25 µs 간격 (carrier 180°) |

### 6.2 PWM 출력 시험 (2단계, VBUS 0 V)

`motorN.command_source`에 쓴다:

1. `requested_mode = DRIVE_DEBUG_COMMAND_MODE_OPEN_LOOP`(2), `requested_open_loop_voltage_v = 0`, `start_requested = 1` → `app.drive_state = OPEN_LOOP_RUNNING`(7). 세 상 모두 **50 % duty, 20 kHz 상보 + 데드밴드**가 나와야 한다.
2. scope로 확인: 주기 50 µs, A/B 데드밴드(설정 750 ns → 실측값으로 TBCLK 가정 확인, `90` Q4), M1↔M2 carrier 180°(`90` Q5).
3. `stop_requested = 1` → 12선 Low.
4. **디버거 정지**: 출력 중 Suspend → 12선이 Low가 되는지 (TZ6 = emulation stop 가정 확인, `90` Q6). Resume 하면 다시 나온다.

### 6.3 Hardware 과전류 trip 확인 (3단계 전에, VBUS 0 V로 가능)

`board_config.c`의 `BOARD_HARDWARE_OVERCURRENT_A`를 일시적으로 아주 작게(예: 0.2 A) 하면 센서 offset 편차·잡음만으로 비교기가 넘는다 → 부팅 직후(offset 보정 중) 또는 open-loop 시작 때:

- 출력이 즉시 Low, `app.drive_state = FAULTED`(6), `fault_manager.latched_fault_mask`에 bit 15(`HARDWARE_OVERCURRENT`).
- `pwm_driver.hardware_trip_count` 증가. **다른 모터는 영향 없음** (X-BAR TRIP4/TRIP5 분리).
- 이 시험으로 "DCAEVT1 trip flag가 서야 한다"는 가정을 확인한다 (`pwm_driver.c`, 확인 필요). 시험 뒤 값을 되돌린다.

### 6.4 Fault 해제

`command_source.fault_clear_requested = 1` → 전류가 1 A 아래이고 hardware trip이 풀렸으면 latch 해제 후 READY. 막히면 `app.fault_clear_blocked_count`가 늘고 요청은 사라진다 (다시 1을 쓴다).

### 6.5 전류·속도 제어 (3단계 이후)

- 전류: `requested_mode = 0`(CURRENT), `requested_i_q_a` 작은 값, `start_requested = 1`. 실행 중 `requested_i_q_a`를 바꾸면 바로 반영.
- 속도: `requested_mode = 1`(SPEED), `requested_speed_rpm`, `start_requested = 1`. 정지는 `stop_requested = 1` (감속 후 PWM off).
- Open-loop 시험 전압은 코드에서 2 V로 제한된다 (`drive_debug_command_source.c`).
