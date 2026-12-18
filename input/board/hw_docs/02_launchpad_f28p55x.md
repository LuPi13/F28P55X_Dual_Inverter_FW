# 02. LAUNCHXL-F28P55X 하드웨어

## 1. MCU와 보드

| 항목 | 값 | 출처 |
|---|---|---|
| MCU | TMS320F28P550SJ9 (100핀 PZ 패키지) | [TI-UG] §2.1, [TI-BRD] `"part": "F28P55x_100PZ"` |
| CPU | 150 MHz C28x + FPU + TMU, 150 MHz CLA, CLB | [TI-WEB] 제품 페이지 |
| 메모리 | Flash 1088 KB | [TI-WEB] |
| 아날로그 | 12비트 ADC ×5, PGA ×3 | [TI-WEB] |
| PWM | 24채널 (ePWM 모듈 12개로 추정) | [TI-WEB], 모듈 수는 (추정) |
| 통신 | CAN-FD(MCAN) ×2, FSI, UART, SPI, I2C | [TI-WEB] |
| 엔코더 | eQEP ×3, 엔코더 커넥터 2개(J12, J13) | [TI-WEB] |
| NPU | 신경망 가속기 (듀얼 예제가 CNN 추론에 사용) | [TI-AN] §5.1 |
| 크기 | 5.5 in × 2.3 in × 0.425 in (139.7 × 58.4 × 10.8 mm) | [TI-UG] §1.3 |
| CMPSS 개수 | (확인 필요 — 데이터시트 SPRSP85) | |

## 2. 전원

- 보드 5 V 공급원: USB, **BoosterPack 1**, **BoosterPack 2**, 보조 전원 커넥터 중 하나 [TI-UG] §1.3.
- 3.3 V는 TPS7A3701 LDO에서 나오고 BoosterPack에도 공급된다. 보드 부품과 같은 3.3 V 면을 쓰며 **총 1 A 한계** [TI-UG] §1.3.
- **JP8**: BoosterPack site 2 헤더의 3.3 V·5 V를 끊는 점퍼. 두 BoosterPack을 동시에 꽂을 때 필요할 수 있다 [TI-UG] §2.1.1.9.
- JP4/JP6 = 3.3 V 추가 접속점, JP5/JP7 = 5 V 추가 접속점. 쓸 때는 다른 전원을 연결하지 말 것 [TI-UG]. JP4의 VDD 핀은 1.2 V 모니터 전용.
- USB 절연 블록이 있어 고전압 시험 중 PC 쪽을 보호할 수 있다 [TI-UG] §2.1.1.11. 어느 점퍼인지는 (확인 필요 — 회로도).

## 3. 스위치

| 스위치 | 역할 | 듀얼 예제 설정 | 출처 |
|---|---|---|---|
| S4 | GPIO4/5(CAN-A)를 온보드 CAN 트랜시버(J14) 또는 BP 헤더로 | (언급 없음) | [TI-UG] §2.1.1.6 |
| S5 | eQEP3(GPIO25/26/30)를 J13 또는 BP 헤더로 | **아래(J13)** | [TI-UG] Table 2-5, [TI-AN] §5.2 |
| S6 | PGA 선택: J3.27/28/29·J1.2를 BP 또는 J10으로 (TS3A27518 경유) | **BP** | [TI-AN] §5.2, [TI-SCH-3] |
| S2 | SCI 라우팅 (GPIO28/29, GPIO15/56) | | [TI-SCH-3] |
| S3 | 부트 모드 (GPIO24/GPIO32, 10 kΩ) | | [TI-SCH-3] |
| S1 | 리셋 버튼 (XRSn, 2.2 kΩ 풀업) | | [TI-SCH-4] |
| SW1, SW2 | 부트 모드 | | [TI-BRD] |

> S5: 회로도상 **1(위) = BoosterPack 헤더(기본값), 0(아래) = QEP 헤더(J13)**. GPIO25/26/30은 SN74LV4053 아날로그 스위치(U11)를 거쳐 둘 중 한쪽으로 간다 [TI-SCH-3].

### 회로도에서 확인한 헤더 경로 [TI-SCH-2, 3, 4] (`source/ti/launchpad_design/SPRR499_schematic.pdf`)

| 헤더 핀 | 경로 | 영향 |
|---|---|---|
| J3.27/28/29 (모터1 전류), J1.2 | **TS3A27518 아날로그 멀티플렉서(U17, S6)** 경유. S6 위 = BP(기본), 아래 = J10 PGA 헤더 | S6을 BP에 둬야 함. 스위치 ON 저항·용량이 신호 경로에 들어감. 0–3.3 V 범위 밖 신호 금지 |
| J1.3/4 (GPIO28/29), J5.43/44 (GPIO15/56) | TS5A23157 아날로그 스위치(U6/U8, S2 SCI_SEL). 기본: GPIO28/29 → XDS110 COM 포트, GPIO15/56 → BP | 기본 설정에서 J1.3/4는 **BP에 연결 안 됨** |
| J1.8 (GPIO24), J2.18 (GPIO32) | 부트 모드 스위치 S3 + 10 kΩ (R38/R39) | 우리 보드에서 부하 금지 |
| J6.53 (GPIO20), J2.13 (GPIO21) | LED 구동은 SN74LVC2G07 버퍼(U7) 입력 + 10 MΩ 풀다운 | LED 부하 없음 → EN 신호로 써도 됨 |
| J5.49/50 (GPIO18/19) | 기본은 20 MHz 수정(Y2) 연결, 헤더 쪽 0 Ω 미실장 | 사용 불가 (기본) |
| J4.40/39 (GPIO0/1), J8.80/79 (GPIO12/13) | 직렬 0 Ω(R7/R8, R49/R50), 병렬 C 미실장 | 없음 |
| J4.32/31 (GPIO4/5) | S4로 CAN 트랜시버(U15, TCAN332G) 또는 BP | |
| GPIO35/37 (J8.75/76, 모터2 W상) | JTAG TDI/TDO 겸용 핀. MCU_TDI/TDO 쪽으로 가는 0 Ω은 미실장, 10 kΩ 풀업(R111/R112)은 MCU_TDI/TDO 측 | 미실장 저항 건너편이라 PWM 핀에 풀업은 없는 것으로 보임 (확인 필요 — 실물 R 실장 여부) |


## 4. BoosterPack 헤더 핀 표

- Site 1(위) = J1·J3(왼쪽, 1–10·21–30) + J4·J2(오른쪽, 40–31·20–11).
- Site 2(아래) = J5·J7(41–50·61–70) + J8·J6(80–71·60–51).
- 모든 ADCIN 신호는 왼쪽 헤더(J1/J3, J5/J7)로 나온다. 각 ADCIN에 직렬 0 Ω(실장)과 병렬 C 패드(미실장)가 있어 RC 필터를 만들 수 있다 [TI-UG] §2.1.1.9.
- 피치는 BoosterPack 표준 2.54 mm로 (추정) — 실물·도면 확인 필요.
- MCU 핀 이름·볼 번호는 [TI-BRD], 기능 라벨은 [TI-PIN], "듀얼 예제" 열은 [TI-EX] `source/dual_axis_servo_drive_hal.c` `HAL_setupGPIOs()`와 `include/dual_axis_servo_drive_user.h` (근거는 04 문서).
- "시험용 출력"과 "진동센서"는 CNN 고장진단 데모 전용이라 모터 구동에는 필요 없다 [C].

### Site 1 왼쪽 (J1: 1–10, J3: 21–30)

| BP | MCU 핀 | 볼 | 듀얼 예제 |
|---|---|---|---|
| 1 | 3V3 | | |
| 2 | ADCINB11/D16/E16/PGA3_INM | 30 | — |
| 3 | GPIO28 / SCIA_RX | 1 | SCI-A RX |
| 4 | GPIO29 / SCIA_TX | 100 | SCI-A TX |
| 5 | (연결 없음) | | |
| 6 | ADCINA7/B30/C3/D12/E30 | 31 | — |
| 7 | GPIO9 / SPIA_CLK | 90 | 진동센서 SPI (CNN용) |
| 8 | GPIO24 (**BOOT1**) | 56 | 시험용 GPIO 출력(TEST4) |
| 9 | GPIO51 / I2CB_SCL | 10 | 시험용 GPIO 출력(TEST2) |
| 10 | GPIO34 / I2CB_SDA | 94 | 시험용 GPIO 출력(TEST1) |
| 21 | 5V | | |
| 22 | GND | | |
| 23 | ADCINA6/D14/E14 | 14 | **M1 VDC** |
| 24 | ADCINB2/C6/E12 | 15 | **M1 VU** (상전압) |
| 25 | ADCINA11/B10/C0/PGA2_OUT | 20 | **M1 VV** |
| 26 | ADCINA14/B14/C4/PGA1_OUT | 19 | **M1 VW** |
| 27 | ADCINA2/B6/C9/PGA1_INP | 17 | **M1 IU** (상전류) |
| 28 | ADCINB3/PGA2_INP | 16 | **M1 IV** |
| 29 | ADCINC1/E11/PGA3_INP | 29 | **M1 IW** |
| 30 | ADCINA1/B7/D11/DACB_OUT | 22 | — |

### Site 1 오른쪽 (J4: 40–31, J2: 20–11)

| BP | MCU 핀 | 볼 | 듀얼 예제 |
|---|---|---|---|
| 40 | GPIO0 / EPWM1A | 79 | **M1 U상 상단** |
| 39 | GPIO1 / EPWM1B | 78 | **M1 U상 하단** |
| 38 | GPIO2 / EPWM2A | 77 | **M1 V상 상단** |
| 37 | GPIO3 / EPWM2B | 76 | **M1 V상 하단** |
| 36 | GPIO10 / EPWM6A | 93 | **M1 W상 상단** |
| 35 | GPIO11 / EPWM6B | 52 | **M1 W상 하단** |
| 34 | GPIO22 / LIN_TX | 83 | **M1 nFAULT** (입력, 반전 패드) |
| 33 | GPIO23 / LIN_RX | 81 | 시험용 출력(CNN 진동신호 표시) |
| 32 | GPIO4 / CANA_TX | 75 | MCAN-A TX (J14용, S4) |
| 31 | GPIO5 / CANA_RX | 89 | MCAN-A RX (J14용, S4) |
| 20 | GND | | |
| 19 | GPIO57 / SPIA_STE | 66 | 진동센서 CS |
| 18 | GPIO32 (**BOOT2**) | 64 | 시험용 출력(NN 추론시간 측정) |
| 17 | GPIO31 | 99 | 시험용 출력(CNN 분류 결과) |
| 16 | XRSn | | (리셋) |
| 15 | GPIO8 / SPIA | 74 | 진동센서 SPI |
| 14 | GPIO17 / SPIA | 55 | 진동센서 SPI |
| 13 | GPIO21 / LED5 | 49 | **M1 EN_GATE** (출력) |
| 12 | GPIO47 | 6 | 시험용 출력(TEST3). `M1_CLR_FAULT_GPIO`로도 정의돼 있으나 미사용 |
| 11 | GPIO48 | 7 | 진동센서 DATA_RDY |

> J2.14/15의 PICO/POCI 라벨이 [TI-BRD](14 = PICO)와 [TI-AN] 표(15 = PICO)에서 다르다. 핀 번호와 GPIO 번호는 일치하므로 PCB에는 영향 없음 (SPI를 쓸 때만 확인).

### Site 2 왼쪽 (J5: 41–50, J7: 61–70)

| BP | MCU 핀 | 볼 | 듀얼 예제 |
|---|---|---|---|
| 41 | 3V3 | | |
| 42 | ADCINC14 | 42 | — |
| 43 | GPIO15 / SCIB_RX | 95 | SCI-B RX |
| 44 | GPIO56 / SCIB_TX | 65 | SCI-B TX |
| 45 | (연결 없음) | | |
| 46 | ADCINA9 | 38 | — |
| 47 | GPIO14 / SPIB_CLK | 96 | 진동센서 SPI |
| 48 | GPIO55 | 43 | — |
| 49 | GPIO18 / I2CA_SCL (X2) | 68 | — (기본 미연결 표시) |
| 50 | GPIO19 / I2CA_SDA (X1) | 69 | — (기본 미연결 표시) |
| 61 | 5V | | |
| 62 | GND | | |
| 63 | ADCINB0/C11 | 41 | **M2 VDC** |
| 64 | ADCINA10/B1/C10 | 40 | **M2 VU** |
| 65 | ADCINA5 | 35 | **M2 VV** |
| 66 | ADCINA4/B8 | 36 | **M2 VW** |
| 67 | ADCINB4/C8 | 39 | **M2 IU** |
| 68 | ADCINB5/D15/E15/PGA3_OUT | 32 | **M2 IV** |
| 69 | ADCINA12/C5 | 28 | **M2 IW** |
| 70 | ADCINA0/B15/C15/DACA_OUT | 23 | — |

### Site 2 오른쪽 (J8: 80–71, J6: 60–51)

| BP | MCU 핀 | 볼 | 듀얼 예제 |
|---|---|---|---|
| 80 | GPIO12 / EPWM7A | 51 | **M2 U상 상단** |
| 79 | GPIO13 / EPWM7B | 50 | **M2 U상 하단** |
| 78 | GPIO6 / EPWM4A | 97 | **M2 V상 상단** |
| 77 | GPIO7 / EPWM4B | 84 | **M2 V상 하단** |
| 76 | GPIO37 / EPWM5A | 61 | **M2 W상 상단** |
| 75 | GPIO35 / EPWM5B | 63 | **M2 W상 하단** |
| 74 | GPIO62 | 46 | **M2 nFAULT** (입력, 반전 패드) |
| 73 | GPIO63 | 47 | — |
| 72 | GPIO58 / CANB_TX | 67 | — |
| 71 | GPIO33 / CANB_RX | 53 | — |
| 60 | GND | | |
| 59 | GPIO27 / SPIB_STE | 59 | 진동센서 CS |
| 58 | GPIO25 (EQEP3A) | 57 | (eQEP3, S5 위치에 따라) |
| 57 | GPIO30 (EQEP3I) | 98 | (eQEP3) |
| 56 | XRSn | | (리셋) |
| 55 | GPIO60 / SPIB | 44 | 진동센서 SPI |
| 54 | GPIO61 / SPIB | 91 | 진동센서 SPI |
| 53 | GPIO20 / LED4 | 48 | **M2 EN_GATE** (출력) |
| 52 | GPIO26 (EQEP3B) | 58 | (eQEP3) |
| 51 | GPIO16 | 54 | 진동센서 DATA_RDY |

## 5. 기타 커넥터

| 커넥터 | 내용 | 출처 |
|---|---|---|
| J12 (QEPA) | EQEP1 A/B/I = GPIO40/41/59, 5V, GND. 5 V 입력을 3.3 V로 레벨 변환 | [TI-BRD], [TI-UG] §2.1.3.3 |
| J13 (QEPB, 실크 "EQEP2") | EQEP3 A/B/I = GPIO25/26/30, 5V, GND | [TI-BRD], [TI-UG] |
| J12·J13 회로 | 핀 순서 **1 A, 2 B, 3 I, 4 +5V0_MCU, 5 GND**. 각 신호에 **1.00 kΩ 풀업(+5V0_MCU) + 1000 pF(GND)** → **SN74LVC8T245PW**(U13, VCCA 3.3 V / VCCB 5 V, DIR = GND → B→A 방향)로 3.3 V 변환. J13 신호는 그 뒤 SN74LV4053(S5)을 거침. 홀 센서(오픈컬렉터) 입력으로도 쓸 수 있는 구조 [C] | [TI-SCH-2] EQEP Connectors, [TI-SCH-3] EQEP Level Shifter |
| J14 | CAN_H, CAN_L, GND (온보드 트랜시버, GPIO4/5) | [TI-PIN], [TI-UG] §2.1.1.6 |
| J11 | FSI (GPIO44/49/50 TX, GPIO52/53/54 RX) | [TI-BRD] |
| J10 | PGA1/2/3 입력 헤더 | [TI-PIN] |
