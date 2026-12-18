# 20. 회로 블록도

> 이 문서와 21–23은 **Altium에서 회로도를 그릴 때 따라 할 사양서**다. Altium 파일은 사용자가 그린다 (AGENTS.md).
> 값·품번은 확정 요구사항(10)과 보유 부품 [U-2026-11-30]에서 고르고, 근거 계산은 `[C]`로 표시한다.

## 1. 전체 구조

```
                         ┌──────────────── LaunchPad LAUNCHXL-F28P55X (Rev A, 위에 꽂힘) ───────────────┐
                         │  site 1 헤더 J1/J3·J4/J2              site 2 헤더 J5/J7·J8/J6               │
                         └───▲──PWM×6──▲─I×3─▲─HALL×3─▲─VDC─▲5V──────▲──PWM×6──▲─I×3─▲─HALL×3─▲─VDC──┘
                             │         │     │        │     │        │         │     │        │
 J_AUX (24 V) ──▶|─┐         │         │     │        │     │        │         │     │        │
                   ├─ VCONV  │         │     │        │     │        │         │     │        │
 J_BUS (48 V) ─┬─▶|─┘  │     │         │     │        │     │        │         │     │        │
               │   TSR 48120 → +12V_GD ─────────────────────────┐   │         │     │        │
               │   TSR 4850  → +5V ─┬─ JP5V → +5V_LP ────────────┼───┘(J3.21)  │     │        │
               │                    ├─ 홀 전원 ×2                │             │     │        │
               │                    └─ LM3940 → +3V3_SNS (ACS725, TLV9062, 홀 풀업, 비교기 기준)
               │                                                 │
               ├── DC 링크 C (전해 + MLCC) ─────────────────────┤
               │                                                 │
               ├── 인버터 1 [22] : UCC27302A×3 + ISC019×6 + ACS725×3 ─▶ J_M1 (U,V,W) ← J_H1 홀
               ├── 인버터 2 [22] : 동일                           ─▶ J_M2 (U,V,W) ← J_H2 홀
               │
               ├── VDC 분압 → TLV9062 버퍼 → VDC_ADC1 (J3.23), VDC_ADC2 (J7.63)       [21 §4]
               └── 제동 초퍼 [21 §5]: 분압 → TLV9062 비교기 ─┐
                                        GPIO62 (CHOP_REQ) ───┴─ 다이오드 OR → TC4420 → CSD19534KCS → J_BR (제동 저항)
```

## 2. Altium 시트 구성 (제안)

| 시트 | 내용 | 사양 문서 |
|---|---|---|
| `00_Top.SchDoc` | 시트 심볼과 연결만 | 이 문서 |
| `01_Power.SchDoc` | 48 V·24 V 입력, 다이오드 OR, TSR ×2, LM3940, LaunchPad 5 V 링크, DC 링크 커패시터 | 21 §1–3 |
| `02_BusSense_Chopper.SchDoc` | VDC 분압·버퍼, 초퍼 비교기·드라이버·MOSFET, 제동 저항 커넥터 | 21 §4–5 |
| `03_Inverter.SchDoc` | **인버터 1채널** (하프브리지 3개, ACS725 3개, 홀 입력, 모터 커넥터) — Altium **Repeat**로 2채널 생성 | 22 |
| `04_LaunchPad_IF.SchDoc` | 2×10 수 헤더 4개, PWM 풀다운, ADC RC, 빈 핀 처리 | 23 |

- 인버터를 한 시트로 그리고 Top 시트에서 `Repeat(M, 1, 2)`로 두 번 넣으면 넷 이름이 `M1_…`, `M2_…`로 갈린다 (Altium multi-channel 기능). 수동으로 두 장 그려도 된다.

## 3. 넷 이름 규칙

| 구분 | 넷 이름 | 설명 |
|---|---|---|
| 전원 | `VBUS` | 48 V DC 링크 (+) |
| | `GND` | 전력·신호 공통 GND (비절연, 한 플레인) |
| | `VAUX`, `VCONV` | 보조 입력, 다이오드 OR 뒤 TSR 입력 |
| | `+12V_GD`, `+5V`, `+5V_LP`, `+3V3_SNS` | 게이트 전원, 5 V, LaunchPad 공급(JP5V 뒤), 센서 3.3 V |
| 모터 n (n = 1, 2), 상 x (U/V/W) | `Mn_PWM_xH`, `Mn_PWM_xL` | LaunchPad → 드라이버 HI/LI |
| | `Mn_GH_x`, `Mn_GL_x` | 게이트 (게이트 저항 뒤) |
| | `Mn_SW_x` | 하프브리지 중점 (HS) |
| | `Mn_HB_x` | 부트스트랩 (+) |
| | `Mn_PH_x` | ACS725 통과 후 모터 단자 |
| | `Mn_Ix`, `Mn_Ix_ADC` | ACS725 VIOUT, RC 뒤 헤더로 |
| | `Mn_HALL_x_RAW`, `Mn_HALL_x` | 홀 헤더 쪽, RC 뒤 LaunchPad 쪽 |
| 버스 센싱 | `VDC_DIV`, `VDC_BUF`, `VDC_ADC1`, `VDC_ADC2` | 분압, 버퍼 출력, 헤더 두 핀 |
| 초퍼 | `CHOP_DIV`, `CHOP_REF`, `CHOP_CMP`, `CHOP_REQ`, `CHOP_LI`, `CHOP_G`, `CHOP_D` | 21 §5 |

## 4. 신호 수 요약

| LaunchPad로 가는 신호 | 모터당 | 합계 |
|---|---|---|
| PWM | 6 | 12 |
| 상전류 ADC | 3 | 6 |
| 홀 | 3 | 6 |
| VDC ADC | 1 | 2 |
| 초퍼 요청 / 상태 | — | 1 / 1(선택) |
| 5 V 공급, GND | — | 1, 4 |
