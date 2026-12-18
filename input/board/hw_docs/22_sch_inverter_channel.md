# 22. 회로 사양 — 인버터 1채널 (시트 03, ×2)

> 한 시트에 모터 1개분을 그리고 Repeat로 2채널을 만든다 (20 §2). 아래 `n`은 1 또는 2, `x`는 U/V/W.
> 값은 `[C]` 제안. 사용자의 기존 보드 Cheap_Inverter(G474 펌웨어가 돌던 보드, `source/cheap_inverter/Cheap_Inverter.pdf`) [CI-쪽]에서 검증된 회로는 그대로 가져온다.

## 1. 하프브리지 1상 (×3)

```
                        +12V_GD
                          │
                 4.7 µF + 0.1 µF (VDD–VSS, 핀 바로 옆)
                          │
 Mn_PWM_xH ─ 47 Ω ─┬─ HI(5)  ┌───┴── VDD(1)          HB(2) ──┬── Mn_HB_x
         10k ∥ 100 pF → GND │  U_x UCC27302A (DDA)          C_BOOT 0.22 µF
                            │                       HS(4) ──┴── Mn_SW_x
 Mn_PWM_xL ─ 47 Ω ─┬─ LI(6)  │                       HO(3) ── R_GH 4.7 Ω ── Q_xH 게이트 (G–S 10 kΩ ∥ C_GS 미실장)
         10k ∥ 100 pF → GND └────── VSS(7) = GND    LO(8) ── R_GL 4.7 Ω ── Q_xL 게이트 (G–S 10 kΩ ∥ C_GS 미실장)
 EP(9) = GND

 VBUS ── Q_xH (D) ;  Q_xH (S) = Mn_SW_x = Q_xL (D) ;  Q_xL (S) ── GND
 Mn_SW_x ── ACS725 IP+ (1,2) → IP− (3,4) ── Mn_PH_x ── J_Mn 모터 단자 x
 C_HF (100 V MLCC, 자리 ×4 / 실장 ×2) : Q_xH 드레인 – Q_xL 소스 바로 옆
```

| 참조 | 부품 | 값 | 근거 [C] |
|---|---|---|---|
| U_x | **UCC27302ADDAR (DDA, SO-8 PowerPAD)** — 보유품 [U-2026-12-08] | | 핀: 1 VDD, 2 HB, 3 HO, 4 HS, 5 HI, 6 LI, 7 VSS, 8 LO, 9 열패드 [DS-UCC27302A Table 4-1]. 부트스트랩 다이오드 내장. DDA 열패드는 리드와 직접 연결되지 않고 기판(=GND)에 연결 → GND에 연결 [DS-UCC27302A Table 4-1 주(4)]. 노출 패드 2.11–2.71 × 2.8–3.4 mm, 랜드 예시 2.71 × 3.4 mm, via 선택 사항 [DS-UCC27302A DDA0008B] |
| C_VDD | 4.7 µF 50 V 3216 + 0.1 µF 1608 | | 데이터시트 권장 0.22–4.7 µF, 부트스트랩 C의 10배 이상 |
| C_BOOT | 0.22 µF 50 V 1608 X7R | | ISC019N08NM7 Qg = **60 nC typ / 78 nC max (0–10 V)** [DS-ISC019] → 12 V 구동 약 72 nC. Qg/ΔV = 72 nC / 0.5 V = 0.14 µF → 0.22 µF. (Cheap_Inverter는 IRFZ44N에 100 nF [CI-6]) |
| R_G (R1, R3) | **4.7 Ω** 1608 [U-2026-12-09 회로도] | | 게이트 링잉이 보이면 조정 (시트 메모) |
| 턴오프 경로 | **없음** — 다이오드 + 저항 병렬 경로 제거 [U-2026-12-09] | | 처음 안은 Cheap_Inverter와 같은 STPS1L40M + 10 Ω [CI-6]. 제거 근거는 08 R39 (데드타임 여유, Miller 턴온 대책은 C_GS) |
| C_GS (C1 = QH G–HS, **C5** = QL G–GND — PCB 기준 2026-12-11. C9는 버스 MLCC) | **값 TBD, 미실장 자리** [U-2026-12-09 회로도] | | 게이트 링잉·Miller 턴온이 보이면 실장 (08 R39) |
| R_GS (R2, R4) | 10 kΩ 1608 | | 드라이버 무전원 시 게이트 방전 |
| R_PD (HI, LI) (R5, R6) | 10 kΩ 1608 | | **PWM 풀다운** — LaunchPad 없음·리셋 시 off (06 §1). 드라이버 내부 풀다운도 있음 [DS] |
| HI/LI 입력 RC (R7/R8, C10/C11) | **47 Ω + 100 pF** [U-2026-12-09 회로도] | | 약 4.7 ns. PWM 선의 오버슈트·언더슈트가 보이면 조정 (시트 메모). 풀다운과 C는 드라이버 핀 쪽 |
| Q_xH, Q_xL | ISC019N08NM7 | | 80 V, RDS(on) 1.9 mΩ max, VGS ±20 V(12 V 구동 여유 충분), **PG-TDSON-8 (5×6 mm)**, RthJC(바닥) 0.8 K/W [DS-ISC019] |
| C_HF | Samsung CL31B225KCHSNNE (2.2 µF 100 V X7R 1206) — **자리 4개, 처음엔 2개 실장, 필요하면 추가** [U-2026-12-08] | | 21 §3 |

배치 주의 [C]:
- 전류 루프(C_HF → Q_xH → Q_xL → GND → C_HF)를 가장 작게. 드라이버는 MOSFET 게이트 가까이, HS 리턴은 Q_xH 소스에 켈빈으로.
- 손납땜: 플레인 연결 패드에는 thermal relief (08 R31). MOSFET 큰 패드는 열풍기 전제.

## 2. 상전류 센싱 (×3)

| 참조 | 부품 | 연결 | 비고 |
|---|---|---|---|
| U_CSx | ACS725LLCTR-20AB-T | IP+ = Mn_SW_x, IP− = Mn_PH_x, VCC = `+3V3_SNS`, GND | 66 mV/A, 영점 1.65 V, ±20 A |
| C_CS | 0.1 µF 1608 | VCC–GND | |
| 6번 핀 FILTER (C14) | **1 nF → GND** | | Cheap_Inverter와 동일 [CI-10]. 내부 저항 1.8 kΩ로 보면 약 88 kHz 1차 LPF → **RF(int) 1.8 kΩ 확인** [DS-ACS725] |
| R_ADC, C_ADC (R9, C13) | **100 Ω + 2.2 nF** [U-2026-12-08 회로도] | VIOUT → `Mn_Ix_ADC` → 헤더 | 약 0.72 MHz. **LaunchPad 헤더 가까이** 배치 (시트 메모, 23 §3). 처음 안은 Cheap_Inverter의 47 Ω + 1 nF [CI-10] |

- 출력 범위 0.33–2.97 V: LaunchPad 모터1 전류 핀은 TS3A27518 멀티플렉서(3.3 V 전원)를 거치므로 범위 안 ✓ (08 R23).
- ACS725를 상 출력 직렬로 두므로 IP 경로 폭은 상전류(20 A peak) 기준. 소자 양쪽 패드에 넓은 동박 (08 R30).

## 3. 홀 센서 입력 (×3, 헤더 1개) — Cheap_Inverter 회로 재사용 [CI-5]

```
J_Hn (2.54 mm 1×5):  1 U   2 V   3 W   4 GND   5 5V      [U-2026-11-30]

+5V ──────────────────────────── J_Hn.5 (홀 전원, 0.1 µF + 1 µF 근처)
+5V ── R_PU 4.7 kΩ ─┬─ Mn_HALL_x_RAW (J_Hn.1/2/3)
                    └─ R_S 100 Ω ─┬─ U_HB 슈미트 버퍼 입력 (nA) ── 출력 (nY) ── Mn_HALL_x → LaunchPad GPIO
                                  C_H 1 nF
                                  GND
U_HB: SN74AC17PWR (6채널 슈미트 버퍼, VCC = +3V3_SNS, 100 nF) — 홀 6선(모터 2개)을 IC 1개로
```

| 항목 | 값 | 근거 |
|---|---|---|
| 풀업 | 4.7 kΩ → **+5V** | Cheap_Inverter와 동일 [CI-5]. 5 V 풀업이 케이블 노이즈 여유가 큼 |
| RC | 100 Ω + **1 nF** (C29/C32/C34/C35/C38/C39) [U-2026-12-11 ECO] | 처음엔 Cheap_Inverter와 같은 100 pF였다. 모터 케이블 결합 대비로 1 nF로 바꿈(08 R60 (8)). τ 100 ns, 풀업 쪽 상승 τ ≈ 4.8 kΩ × 1 nF ≈ 5 µs — 홀 주기 대비 무시 [C] |
| 버퍼 | SN74AC17PWR, 3.3 V 전원 | Cheap_Inverter와 동일, **보유** [U-2026-11-30]. 출력이 3.3 V라 LaunchPad GPIO에 안전 |
| 핀 배치 (PW, TSSOP-14) | 1 1A, 2 1Y, 3 2A, 4 2Y, 5 3A, 6 3Y, **7 GND**, 8 4Y, 9 4A, 10 5Y, 11 5A, 12 6Y, 13 6A, **14 VCC**. 열패드 없음 | [DS-SN74AC17 Fig. 4-1] |
| 5 V 입력 / 3.3 V 전원 | 절대최대 VI = −0.5 ~ VCC+0.5 V이지만 **입력 클램프 전류 IIK ±20 mA를 지키면 넘어도 된다** [DS-SN74AC17 §5.1 주(2)]. 우리 경우 (5 − 3.3 − 약 0.6 V) / (4.7 kΩ + 100 Ω) ≈ **0.23 mA/선**, 6선 ≈ 1.4 mA → 한계의 약 1 % [C]. 단 권장 동작 조건(VI 0 ~ VCC)은 벗어남 → Cheap_Inverter에서 동작 확인된 방식 [CI-5]. 이 전류는 `+3V3_SNS`로 들어가지만 ACS725 부하(약 60 mA)가 흡수 | |
| 문턱 (VCC 3 V) | VT+ 약 1.2–1.5 V, VT− 약 0.7–0.8 V, 히스테리시스 약 0.5–0.6 V (표가 깨져 읽힘 — 원본 확인) | [DS-SN74AC17 §5.5] |
| 대안 [C] | 권장 조건까지 지키려면 풀업을 `+3V3_SNS`로(노이즈 여유는 줄어듦), 또는 5 V 내성 입력 버퍼(SN74LVC17 계열) | |
| 남는 채널 | 6채널 모두 사용 (모터 2 × 3) | |

## 4. 모터 커넥터

| 참조 | 부품 | 핀 |
|---|---|---|
| J_Mn | **BR-1100C 3P** (2P·3P 모두 보유 [U-2026-11-30]) | 1 Mn_PH_U, 2 Mn_PH_V, 3 Mn_PH_W |

## 5. LaunchPad 연결 (이 시트의 포트)

| 포트 | 모터1 | 모터2 |
|---|---|---|
| `Mn_PWM_UH/UL` | GPIO0/1 (J4.40/39) | GPIO12/13 (J8.80/79) |
| `Mn_PWM_VH/VL` | GPIO2/3 (J4.38/37) | GPIO6/7 (J8.78/77) |
| `Mn_PWM_WH/WL` | GPIO10/11 (J4.36/35) | GPIO37/35 (J8.76/75) |
| `Mn_IU/IV/IW_ADC` | J3.27/28/29 | J7.67/68/69 |
| `Mn_HALL_U/V/W` | GPIO23 (J4.33) / GPIO31 (J2.17) / GPIO48 (J2.11) | GPIO63 (J8.73) / GPIO16 (J6.51) / GPIO55 (J5.48) |

자세한 헤더 표는 23.
