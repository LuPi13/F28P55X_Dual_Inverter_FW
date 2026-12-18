# 02. MCU 핀 배정

> 보드가 이미 제작되어 **바꿀 수 없다.** 원본: [HW-23 §1-1](헤더 핀 ↔ 넷), [HW-SCH] board_mount 시트(넷 연결 확인), [HW-04](ADC 모듈 배분). GPIO mux 값은 [DL `pin_map.h`].
> PWM·전류·VDC 배치는 TI 듀얼 예제(`LPVER_RELEASE`, BOOSTXL-3PHGANINV 핀아웃)와 같다 [HW-04 §1–2]. 홀·초퍼·EN/fault만 다르다 [HW-04 §4].

## 1. PWM (ePWM, A = 상단 H, B = 하단 L)

| 모터 | 상 | ePWM | H (A) | L (B) | LaunchPad 핀 (H / L) |
|---|---|---|---|---|---|
| M1 | U | **EPWM1** | GPIO0 | GPIO1 | J4.40 / J4.39 |
| M1 | V | **EPWM2** | GPIO2 | GPIO3 | J4.38 / J4.37 |
| M1 | W | **EPWM6** | GPIO10 | GPIO11 | J4.36 / J4.35 |
| M2 | U | **EPWM7** | GPIO12 | GPIO13 | J8.80 / J8.79 |
| M2 | V | **EPWM4** | GPIO6 | GPIO7 | J8.78 / J8.77 |
| M2 | W | **EPWM5** | GPIO37 | GPIO35 | J8.76 / J8.75 |

- 게이트 드라이버 입력은 **액티브 하이**(HI → HO, LI → LO, 비반전) [DS-UCC27302A]. 보드에 10 kΩ 풀다운 → MCU 리셋·LaunchPad 없음 = 모든 FET off [HW-22 §1].
- 상보 출력 + 데드밴드(AHC: Active High Complementary)로 설정한다. 드라이버 interlock은 백업이다 (`01` §1).
- GPIO35/37은 JTAG TDI/TDO 겸용 핀이다(`GPIO_35_TDI`, `GPIO_37_…`) [DL `pin_map.h`]. LaunchPad에서 MCU TDI/TDO 쪽 0 Ω이 미실장이라 PWM 핀에 걸리는 풀업은 없는 것으로 보인다 [HW-02 §3] (확인 필요 — 실물). TI 예제도 이 핀을 EPWM5로 쓴다 [TI-EX].
- PWM 주파수 **20 kHz** [U-2026-11-30]. 두 모터 캐리어의 위상 관계는 미정 → `90`.

## 2. ADC

ADC 결과는 12비트, 0–3.3 V. 한 모터의 3상 전류가 **서로 다른 ADC 모듈**에서 같은 순간에 변환되도록 짜여 있다 [HW-04 §3].

| 신호 | 넷 | LaunchPad 핀 | 핀 이름 | 읽는 ADC / 채널 (TI 예제 기준) | 트리거 (TI 예제) |
|---|---|---|---|---|---|
| M1 IU | `M1_IU_ADC` | J3.27 | ADCINA2 | **ADC-A ch2** | EPWM1 SOCA |
| M1 IV | `M1_IV_ADC` | J3.28 | ADCINB3 | **ADC-B ch3** | EPWM1 SOCA |
| M1 IW | `M1_IW_ADC` | J3.29 | ADCINC1 | **ADC-C ch1** | EPWM1 SOCA |
| M1 VDC | `VDC_ADC1` | J3.23 | ADCINA6 = D14 | **ADC-D ch14** | EPWM1 SOCA |
| M2 IU | `M2_IU_ADC` | J7.67 | ADCINC8 = B4 | **ADC-C ch8** | EPWM7 SOCA |
| M2 IV | `M2_IV_ADC` | J7.68 | ADCIND15 = B5 | **ADC-D ch15** | EPWM7 SOCA |
| M2 IW | `M2_IW_ADC` | J7.69 | ADCINA12 = C5 | **ADC-A ch12** | EPWM7 SOCA |
| M2 VDC | `VDC_ADC2` | J7.63 | ADCINB0 = C11 | **ADC-B ch0** | EPWM7 SOCA |

[HW-04 §1–2], [TI-EX `include/dual_axis_servo_drive_user.h`]

- **M1 전류 3선(J3.27–29)은 LaunchPad의 TS3A27518 아날로그 멀티플렉서(S6)를 지난다** → S6 = BP 필수, 스위치 저항·용량이 경로에 들어감 → ADC 샘플 시간(ACQPS)을 M2보다 여유 있게 (확인 필요 — 실측) [HW-08 R23].
- ADC-A·B·C·D를 **두 모터가 같이 쓴다** (예: ADC-A = M1 IU + M2 IW). 두 모터의 SOC가 같은 순간에 걸리면 한 ADC 안에서 순서대로 변환된다 → 캐리어 위상·SOC 우선순위 설계 필요 → `90`.
- ADC-E는 쓰지 않는다.
- 보드 쪽 필터: 각 전류선 100 Ω + 2.2 nF(헤더 근처) [HW-22 §2], VDC는 47 Ω + 1 nF [HW-21 §4]. LaunchPad 쪽 51 Ω/1 nF 개조는 하지 않는다 [HW-08 R7].
- 비어 있는 아날로그 핀(예제의 상전압 자리 J3.24–26, J7.64–66 등)은 **보드에서 미연결(NC)** — 확장 신호를 넣으려면 점퍼선 [HW-23 §2].
- PGA는 쓰지 않는다. J3.25/J3.26/J7.68은 PGA 출력과 같은 핀이라 PGA를 켜면 충돌 [HW-08 R9].

## 3. 하드웨어 과전류 (CMPSS)

CMPSS 4개 × H/L = 비교기 8개 → 모터당 **V·W 두 상**만 양방향 감시, U상은 ADC로 소프트웨어 검사 [HW-06 §4].

| CMPSS | 감시 | 핀 | **H/L 입력 mux 번호** |
|---|---|---|---|
| CMPSS1 | M2 IV | B5/D15 (J7.68) | **5** |
| CMPSS2 | M2 IW | A12 (J7.69) | **1** ← TI 예제는 0으로 설정(오류 의심) |
| CMPSS3 | M1 IV | B3 (J3.28) | **3** |
| CMPSS4 | M1 IW | C1 (J3.29) | **2** |

[HW-06 §4] (mux 표 출처: C2000Ware `driverlib/.meta/cmpss/cmpss_inputSignals.js`, F28P55x)

- ⚠ TI 예제 `hal.c:880–884`는 CMPSS2에 `ASysCtl_selectCMPHPMux(…SELECT_2, 0)`, 주석 "A12/CMP2_P0"을 쓴다. 표에서 mux 0은 A4/B8(예제의 M2 VW 상전압 핀)이고 A12는 mux 1이다 [HW-08 R34]. **코드를 쓰기 전에 F28P55x 데이터시트 표로 한 번 더 확인**한다.
- 트립 경로: CMPSS 출력 → ePWM X-BAR → 해당 모터 ePWM 3개의 DC 이벤트/트립존 (TI 예제 방식, OST/DCAEVT1) [HW-03 §4]. 모터1 트립이 모터2를 끄지 않게 X-BAR TRIP 번호를 모터별로 나눈다 [C].

## 4. 홀 센서 (GPIO 입력, 3.3 V)

| 모터 | 홀 U | 홀 V | 홀 W |
|---|---|---|---|
| M1 | **GPIO23** (J4.33) | **GPIO31** (J2.17) | **GPIO48** (J2.11) |
| M2 | **GPIO63** (J8.73) | **GPIO16** (J6.51) | **GPIO55** (J5.48) |

[HW-23 §1-1], [HW-SCH] board_mount

- 모터 홀 헤더 J_H1/J_H2: 1 U, 2 V, 3 W, 4 GND, 5 5V [U-2026-11-30]. J_H1은 180° 회전 배치라 두 헤더의 핀 순서가 좌우 반대로 보인다 [HW-08 R55 (9)] → 결선 시 실크·1번 핀 확인.
- GPIO63의 다른 기능은 `EPWM10_B`다 [DL `pin_map.h`]. EPWM10A를 초퍼(GPIO62)에 쓰더라도 **GPIO63은 GPIO 입력으로 둔다.**
- **eCAP은 2개뿐**(ECAP1, ECAP2) [DL `inc/hw_memmap.h`] → 홀 6선 각각에 eCAP을 줄 수 없다. 캡처 방식은 `90`에서 결정.
- 신호 체인과 논리는 `03` §3.

## 5. 제동 초퍼

| 신호 | GPIO | LaunchPad 핀 | 방향 | 내용 |
|---|---|---|---|---|
| `CHOP_REQ` | **GPIO62 = EPWM10A** (mux `GPIO_62_EPWM10_A`) | J8.74 | 출력 | High = 초퍼 MOSFET 켬 (하드웨어 비교기 출력과 다이오드 OR). 보드 10 kΩ 풀다운 [HW-21 §5-2], [U-2026-12-08] |
| `CHOP_STAT` | **GPIO22** | J4.34 | 입력 | 하드웨어 비교기 출력(`CHOP_CMP`)을 10 kΩ로 받음. High = 버스가 하드웨어 문턱을 넘어 비교기가 초퍼를 켠 상태. **`CHOP_REQ`에 의한 동작은 반영하지 않는다** [HW-SCH] chopper |

- TI 예제는 GPIO22·GPIO62를 게이트 드라이버 nFAULT 입력(패드 반전, Input X-BAR INPUT1/2)으로 설정한다 [TI-EX `user.h`, `hal.c:1207–1279`]. **그 설정을 지우고** GPIO22 = 일반 입력, GPIO62 = EPWM10A 출력으로 바꾼다 [HW-04 §4].

## 6. 쓰지 않는 핀·주의 핀

| 핀 | 이유 |
|---|---|
| GPIO24 (J1.8), GPIO32 (J2.18) | 부트 모드 핀. 보드에서 미연결 [HW-08 R3] |
| XRSn (J2.16, J6.56) | 리셋. 미연결 [HW-08 R4] |
| GPIO21 (J2.13), GPIO20 (J6.53) | TI 예제의 게이트 EN. 우리 보드 미연결. LaunchPad LED5/LED4를 버퍼(SN74LVC2G07)로 구동 [HW-02 §3] → **ISR 시간 측정용 디버그 GPIO 후보** [C] |
| GPIO4/5 | CAN-A → S4로 LaunchPad 트랜시버(J14) [HW-02 §3] |
| GPIO28/29 | 기본 S2 설정에서 XDS110 가상 COM 포트 [HW-08 R24] → USB 디버그 콘솔로 사용 가능 |
| GPIO18/19 | 20 MHz 수정 [HW-02 §3] |
| GPIO25/26/30 | eQEP3 / S5. 미사용 |
| 그 외 헤더 핀 | 보드에서 모두 NC [HW-23 §2] |
