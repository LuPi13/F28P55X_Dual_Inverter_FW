# 04. 모터1·모터2 신호 → LaunchPad 핀 배치

> 기본 원칙: PWM·ADC는 TI 듀얼 예제(`LPVER_RELEASE`)와 같은 배치를 따르고, 홀·EN·fault만 우리 보드에 맞게 바꾼다(§4). [U] 확정 전까지는 **제안**이다.
> §1–3은 예제 원본 배치, §4는 변경안이다.
> 근거: [TI-EX] `include/dual_axis_servo_drive_user.h` (M1_/M2_ 정의), `source/dual_axis_servo_drive_hal.c` `HAL_setupGPIOs()`. 핀 번호 ↔ MCU 핀은 [TI-BRD].

## 1. 모터1 (Site 1)

| 신호 | 방향(보드→LP) | MCU | BP 핀 | ADC 채널(예제가 읽는 ADC) | 비고 |
|---|---|---|---|---|---|
| U상 상단/하단 게이트 | ← | GPIO0 / GPIO1 (EPWM1A/B) | J4.40 / 39 | | |
| V상 상단/하단 | ← | GPIO2 / GPIO3 (EPWM2A/B) | J4.38 / 37 | | |
| W상 상단/하단 | ← | GPIO10 / GPIO11 (EPWM6A/B) | J4.36 / 35 | | |
| 게이트 enable | ← | GPIO21 | J2.13 | | LaunchPad LED5와 공유 |
| fault (액티브 로우) | → | GPIO22 | J4.34 | | X-BAR INPUT1 |
| IU 상전류 | → | ADCINA2 | J3.27 | ADC-A ch2 | |
| IV 상전류 | → | ADCINB3 | J3.28 | ADC-B ch3 | CMPSS3 과전류 |
| IW 상전류 | → | ADCINC1 | J3.29 | ADC-C ch1 | CMPSS4 과전류 |
| VDC | → | ADCINA6 (=D14) | J3.23 | ADC-D ch14 | |
| VU 상전압 | → | ADCINB2 | J3.24 | ADC-B ch2 | |
| VV 상전압 | → | ADCINA11 | J3.25 | ADC-A ch11 | 이 핀은 PGA2_OUT이기도 함 |
| VW 상전압 | → | ADCINC4 (=A14/B14) | J3.26 | ADC-C ch4 | 이 핀은 PGA1_OUT이기도 함 |
| 엔코더 | → | GPIO40/41/59 (eQEP1) | LaunchPad J12 (BP 헤더 아님) | | 5 V 엔코더, LP가 레벨 변환 |

## 2. 모터2 (Site 2)

| 신호 | 방향 | MCU | BP 핀 | ADC 채널 | 비고 |
|---|---|---|---|---|---|
| U상 상단/하단 | ← | GPIO12 / GPIO13 (EPWM7A/B) | J8.80 / 79 | | |
| V상 상단/하단 | ← | GPIO6 / GPIO7 (EPWM4A/B) | J8.78 / 77 | | |
| W상 상단/하단 | ← | GPIO37 / GPIO35 (EPWM5A/B) | J8.76 / 75 | | |
| 게이트 enable | ← | GPIO20 | J6.53 | | LaunchPad LED4와 공유 |
| fault | → | GPIO62 | J8.74 | | X-BAR INPUT2 |
| IU | → | ADCINC8 (=B4) | J7.67 | ADC-C ch8 | |
| IV | → | ADCIND15 (=B5) | J7.68 | ADC-D ch15 | CMPSS1 과전류. 이 핀은 PGA3_OUT이기도 함 |
| IW | → | ADCINA12 (=C5) | J7.69 | ADC-A ch12 | CMPSS2 과전류 |
| VDC | → | ADCINB0 (=C11) | J7.63 | ADC-B ch0 | |
| VU | → | ADCINC10 (=A10/B1) | J7.64 | ADC-C ch10 | |
| VV | → | ADCINA5 | J7.65 | ADC-A ch5 | |
| VW | → | ADCINB8 (=A4) | J7.66 | ADC-B ch8 | |
| 엔코더 | → | GPIO25/26/30 (eQEP3) | LaunchPad J13 (S5 아래) | | 같은 GPIO가 J6.58/52/57에도 나옴 |

## 3. 동시 샘플링 구조 [C]

- 모터1 전류: A·B·C ADC, VDC는 D. 모터2 전류: C·D·A ADC, VDC는 B. → 한 모터의 3상 전류가 **서로 다른 ADC 3개**에서 같은 순간에 변환된다.
- 모터1은 EPWM1 SOCA, 모터2는 EPWM7 SOCA로 트리거 [TI-EX `M*_ADC_TRIGGER_SOC`]. 두 모터 PWM의 위상 관계는 펌웨어에서 정한다 (확인 필요).
- 따라서 **전류 신호를 다른 핀으로 옮기면 ADC 배분이 깨질 수 있다.** 옮길 때는 같은 ADC 문자를 유지하는지 확인한다.

## 4. 우리 보드에 맞춘 변경안 [C]

엔코더 대신 홀 센서, EN/fault 핀 없는 게이트 드라이버, ACS725 전류센서를 쓰기 때문에 [U-2026-11-30] 예제 배치에서 아래만 바꾼다. PWM·전류·전압 ADC 핀은 예제 그대로 둔다.

| 신호 | 예제 | 변경안 | 이유 |
|---|---|---|---|
| 엔코더 | eQEP1 (J12), eQEP3 (J13) | 사용 안 함 | 엔코더 없음 |
| 모터1 홀 A/B/C | — | **GPIO23 (J4.33), GPIO31 (J2.17), GPIO48 (J2.11)** | site 1의 빈 GPIO, 부트 핀 아님 |
| 모터2 홀 A/B/C | — | **GPIO63 (J8.73), GPIO16 (J6.51), GPIO55 (J5.48)** | site 2의 빈 GPIO |
| 게이트 enable | GPIO21 / GPIO20 → 드라이버 EN | 같은 GPIO로 **PWM 버퍼 /OE** 제어 (버퍼를 넣을 경우) | 후보 드라이버 SOIC/TSSOP에 EN 핀 없음 (06 §1) |
| fault 입력 | GPIO22 / GPIO62 ← 드라이버 nFAULT | GPIO22 = `CHOP_STAT` 입력, **GPIO62 = `CHOP_REQ` 출력 (EPWM10A)** [U-2026-12-08] | 드라이버 fault 출력 없음. **펌웨어 수정점**: 예제의 `M2_nFAULT_GPIO`(GPIO62, 입력·패드 반전·X-BAR INPUT2, `user.h`, `hal.c:1207–1279`) 설정을 지우고 EPWM10A 출력으로 바꿀 것. GPIO22도 nFAULT(X-BAR INPUT1) 설정 제거 |
| 상전류 | BOOSTXL 증폭기 출력 (0.1 V/A, ±16.5 A) | ACS725 출력 (66 mV/A, ±20 A) | 핀 동일, 스케일만 펌웨어에서 변경 |
| 상전압 VU/VV/VW | J3.24–26, J7.64–66 | **사용 안 함 (빈 핀)** | 홀 센서로 flying start 가능 → 불필요 (06 §4) |
| 하드웨어 과전류 | CMPSS: 모터1 V·W, 모터2 V·W | 같음 (CMPSS3/4, CMPSS1/2) | 06 §4 배분표 |

- 홀 입력은 Input X-BAR로 eCAP이나 인터럽트에 연결할 수 있어서 어느 GPIO든 쓸 수 있다고 본다 (확인 필요 — F28P55x TRM의 Input X-BAR 범위).
- 홀 센서는 5 V 전원, 풀업 필요 [U-2026-11-30] → **3.3 V 풀업 + RC 필터**로 받는다 (MCU 핀 5 V 내성 없음 — (추정)).
- 홀 헤더(2.54 mm 1×5) 순서: U, V, W, GND, 5V [U-2026-11-30]. U/V/W 홀 = 위 표의 A/B/C.
- J6.58/52/57(GPIO25/26/30)은 S5 스위치에 따라 J13과 공유되므로 홀에 쓰지 않는다 (08 R5).

## 5. 남는 핀 (우리 보드가 추가로 쓸 수 있는 것)

| 용도 후보 | BP 핀 | MCU | 비고 |
|---|---|---|---|
| 아날로그 (온도 등) | J1.2 | ADCINB11 (PGA3_INM) | |
| 아날로그 | J3.24 / J3.25 / J3.26 | ADCINB2 / ADCINA11 / ADCINC4 | 예제의 모터1 상전압 자리 — 상전압 미사용으로 빔 |
| 아날로그 | J7.64 / J7.65 / J7.66 | ADCINC10 / ADCINA5 / ADCINB8 | 예제의 모터2 상전압 자리 — 빔 |
| 아날로그 | J1.6 | ADCINA7/C3 | |
| 아날로그 | J3.30 | ADCINA1/B7 (DACB_OUT) | |
| 아날로그 | J5.42 | ADCINC14 | |
| 아날로그 | J5.46 | ADCINA9 | |
| 아날로그 | J7.70 | ADCINA0 (DACA_OUT) | |
| 디지털 | J2.12 GPIO47 (그 외 J4.33·J2.17·J2.11·J8.73·J6.51·J5.48은 §4에서 홀에, J8.74 GPIO62는 `CHOP_REQ`에 배정) | | 예제에서는 CNN 데모 시험용 — 모터 구동엔 불필요 |
| CAN | **LaunchPad 온보드 CAN 트랜시버(TCAN332G) + J14 커넥터 사용 추천** — 우리 보드에 CAN 회로 불필요. S4 = 트랜시버 쪽, 종단 120 Ω은 JP9 [TI-SCH-2, 3] | | CANopen 유지 [U-2026-11-30] |
| 피할 것 | J1.8 GPIO24(BOOT1), J2.18 GPIO32(BOOT2), J2.16·J6.56 XRSn | | 리셋 시 상태 주의 → 08 R3, R4 |
