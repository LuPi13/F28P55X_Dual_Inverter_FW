# F28P55X 듀얼 3상 인버터 — 지식 베이스

LAUNCHXL-F28P55X LaunchPad를 꽂아 PMSM/BLDC 모터 2개를 구동하는 듀얼 3상 인버터 PCB의 설계 지식 모음.
펌웨어 출발점은 TI MotorControl SDK의 F28P55x 듀얼 모터 예제다(하드웨어 기준: LAUNCHXL-F28P55X 1개 + BOOSTXL-3PHGANINV 2개).

## 문서 목록

| 파일 | 내용 |
|---|---|
| [01_ti_c2000_primer.md](01_ti_c2000_primer.md) | **TI 처음 쓰는 사람용**: 개발 도구, STM32 ↔ C2000 용어 대응, 예제 돌리는 순서 |
| [02_launchpad_f28p55x.md](02_launchpad_f28p55x.md) | LaunchPad 하드웨어: MCU, 전원, 스위치·점퍼, **BoosterPack 헤더 80핀 표** |
| [03_ti_dual_motor_example.md](03_ti_dual_motor_example.md) | TI 듀얼 모터 예제 분석(제어 방식, 센싱 스케일, 보호, LaunchPad 개조) + 다른 후보 예제 |
| [04_pin_function_map.md](04_pin_function_map.md) | **모터1·모터2 신호 → 핀 배치** (예제 호환 기준 + 홀·EN·fault 변경안), 남는 핀 |
| [05_firmware_g474_port.md](05_firmware_g474_port.md) | 기존 G474 펌웨어(홀 + EEMF/PLL 센서리스) 요약과 F28P55x 이식 방향 |
| [06_power_stage_parts.md](06_power_stage_parts.md) | **전력단 후보 비교**: 게이트 드라이버 3종, ISC019N08NM7, ACS725-20AB |
| [07_power_tree_and_mounting.md](07_power_tree_and_mounting.md) | **전원 트리**(TSR 0.6, LM3940), LaunchPad 5 V 공급 방식 비교, 장착 방식, 제동 초퍼 |
| [08_review_notes.md](08_review_notes.md) | 검산·리스크 의견 (Claude) |
| [20_block_diagram.md](20_block_diagram.md) | **회로 블록도**, Altium 시트 구성, 넷 이름 규칙 |
| [21_sch_power_chopper.md](21_sch_power_chopper.md) | 회로 사양: 입력·다이오드 OR, TSR·LM3940, DC 링크 C, VDC 센싱, 제동 초퍼(비교기 값 계산) |
| [22_sch_inverter_channel.md](22_sch_inverter_channel.md) | 회로 사양: 인버터 1채널(UCC27302A, ISC019, ACS725, 홀 입력, 모터 커넥터) |
| [24_pcb_layout.md](24_pcb_layout.md) | **PCB 배치·배선 체크리스트**: 순서(room 복사), 층 구성, 규칙, LaunchPad 좌표, 하프브리지·ACS725·초퍼 배치 |
| [30_purchase_list.md](30_purchase_list.md) | **구매 목록** (100 V MLCC, 쇼트키 2종, 2×10 헤더) — 디바이스마트 재고·단가 2026-11-30 |
| [23_sch_launchpad_interface.md](23_sch_launchpad_interface.md) | 회로 사양: LaunchPad 헤더 80핀 연결표, LaunchPad 점퍼·스위치 설정 |
| [10_requirements.md](10_requirements.md) | **확정 요구사항** (사용자 답변만) |
| [90_open_questions.md](90_open_questions.md) | 아직 모르는 것·물어볼 것 |

## 출처 표기 규칙

모든 사실에 출처 태그를 단다. 출처가 없으면 `(추정)` 또는 `(확인 필요)`로 표시한다.

| 태그 | 원본 |
|---|---|
| `[TI-BRD]` | `source/ti/LAUNCHXL_F28P55X.syscfg.json` — C2000Ware 26.02의 SysConfig 보드 정의 (헤더 핀 번호 ↔ MCU 핀) |
| `[TI-PIN]` | `source/ti/SPAZ056_LAUNCHXL-F28P55X_pinout_map.pdf` — LaunchPad 핀맵 카드 |
| `[TI-SCH-n]` | `source/ti/launchpad_design/SPRR499_schematic.pdf` n쪽 — LaunchPad 회로도 |
| `[TI-DF]` | TI 디자인 파일 SPRR498C (LaunchPad Rev C = MCU133C): `source/ti/launchpad_design/MCU133C_Sources/` Altium 원본, `MCU133C.step`, 좌표는 ODB++에서 추출 |
| `[TI-UG]` | SPRUJC0A, LAUNCHXL-F28P55X User's Guide (ti.com 웹 열람, 2026-11-30) |
| `[TI-EX]` | 듀얼 모터 예제 소스 `C:\ti\c2000\C2000Ware_MotorControl_SDK_6_00_00_00\solutions\edge_ai_fault_detection_with_mc\dual_mc_with_cnn_f28p55x` (파일명:줄) |
| `[TI-AN]` | `source/ti/Motor_Fault_Detection_Using_Embedded_AI_Models.pdf` §5 (위 예제의 하드웨어 셋업) |
| `[TI-SDK]` | 로컬 MotorControl SDK 6.00 폴더 구조·다른 예제 |
| `[TI-WEB]` | ti.com 제품 페이지·릴리스 노트 (웹 검색, 2026-11-30) |
| `[G474-…]` | 사용자의 기존 펌웨어 github.com/LuPi13/G474RE_DNC_motor_control 커밋 47d8804 (파일:줄) |
| `[DS-…]` | `source/datasheets/` 데이터시트 사본 (DRV8300 SLVSFG5D, UCC27302A SLUSFV5, UCC27282-Q1 SLUSDN5D, TRACO TSR 0.6WI, ISC019N08NM7 Rev 1.2, STPS3H100 Doc ID 16776 Rev 1, SN74AC17 SCASE23 2024-11, TLV906x, TC4420/TC4429 DS21419D, CSD19534KCS SLPS530A (파일명은 "SCD19534KCS"), DIT100N10 2023-10-27, `[DS-ESK]` KEMET ESK108M063AM7AA 사양 시트 2026-12-10, `[DS-ACS725]` Allegro ACS725 (2025-12-09판), `[DS-LM3940]` LM3940 SNVS114G) |
| `[CI-n]` | `source/cheap_inverter/Cheap_Inverter.pdf` n쪽 — 사용자의 기존 보드(G474 펌웨어 대상) 회로도 |
| `[U-날짜]` | 사용자(전완) 답변 |
| `[C]` | Claude의 계산·분석 (검증 전 의견) |

## 현재 상태 (2026-11-30)

- Altium 프로젝트만 생성됨, 회로도·PCB 없음.
- PC에 CCS(`C:\ti\ccs2110`), C2000Ware 26.02, MotorControl SDK 6.00이 이미 설치돼 있음 (로컬 확인).
- TI의 F28P55x 듀얼 모터 예제를 찾아 핀 배치와 하드웨어 조건을 정리함 → 03, 04.
- 1라운드 인터뷰 반영 [U-2026-11-30]: 엔코더 없음(홀 + EEMF/PLL 센서리스), 48 V, 채널당 <20 A(ACS725-20AB), MOSFET ISC019N08NM7, 게이트 드라이버 후보 3종, BOOSTXL 없음 → 10.
- 방향 [C]: 제어는 기존 G474 펌웨어를 이식(05), TI 예제는 핀·HAL 참고. 게이트 드라이버는 UCC27302A ×6 추천(06).
- 가장 큰 리스크: 모터 2개 × 40 kHz를 F28P55x CPU 시간 안에 넣기 (08 R15).
- 2라운드 반영 [U-2026-11-30]: UCC27302A, 보조 전원 TSR 0.6-48xxWI + LM3940, LaunchPad는 인버터 보드 위, 다이나모 기본 + 2륜 가능, 48 V 공유, 회생 불가 → 제동 초퍼.
- LaunchPad 회로도(SPRR499) 확보 → 헤더 경로의 멀티플렉서·스위치 확인 (02 §3).
- 3라운드 반영 [U-2026-11-30]: 5 V는 B안(보드 공급 + USB 절연) + 보조 입력, 게이트 12 V, PWM 20 kHz, 제동 저항 300 W 10/15/22 Ω 보유, 48 V는 PSU 또는 FSBB(양방향).
- TI 디자인 파일 SPRR498C(Altium 원본, STEP) 확보 → LaunchPad 헤더·고정 구멍 좌표 확정 (07 §4).
- 4라운드 반영 [U-2026-11-30]: 제동 저항 10 Ω 기본, FSBB V2 OV 52 V(변경 가능), 돌입 전류는 공급원 쪽 대책으로 충분, 커넥터 BR-1100C + 홀 2.54 mm 헤더, 4층(외 1 oz/내 0.5 oz), 손납땜.
- 5라운드 반영 [U-2026-11-30]: 보조 입력 24 V(BR-1100C), FSBB V2 OV 57 V로 변경 동의, 외층 1 oz 유지, MOSFET NTC 없음, 홀 헤더 U/V/W/GND/5V.
- 6라운드 반영 [U-2026-11-30]: 63% 토크 한계 수용, 핀 배치(04 §4) 동의, CANopen 유지·UART 없음, 전압 센서 보유품 → 06 §4.
- 7라운드 반영 [U-2026-11-30]: 상전압 센싱 없음, PWM 풀다운만, CAN은 LaunchPad J14, 비교기 IC 없음 → 초퍼 비교기는 TLV9062, 보유 LaunchPad는 Rev A(MCU133A). CMPSS 배분표 → 06 §4.
- 8라운드 반영 [U-2026-11-30]: 초퍼 비교기 TLV9062, LaunchPad 치수 실측 일치, G474 코드 그대로 이식 방향.
- 9라운드 [U-2026-11-30]: 산출물은 Markdown, 수동소자는 1608/3216 E24 칩저항·칩세라믹, 1 mF/63 V 전해 보유 → 블록도·회로 사양 20–23 작성.
- 10라운드 [U-2026-11-30]: Cheap_Inverter(G474 펌웨어 보드) 회로 재사용 — ACS725 FILTER 1 nF, 홀 5 V 풀업 + 100 Ω/100 pF + SN74AC17, 게이트 10 Ω + STPS1L40M 턴오프, TSR·LM3940 33 µF 전해. ISC019 Qg 60 nC 반영. 100 V MLCC 등 구매 목록 → 90 G10.
- 11라운드 [U-2026-11-30]: SN74AC17PWR 보유 확인, 구매품 디바이스마트 조회 → 30.
- 12라운드 [U-2026-11-30]: 버스 MLCC 1206 확정, LaunchPad 헤더는 연구실 핀헤더 잘라 사용. **사양 단계 완료.**
- 13라운드 [U-2026-11-30]: 버스 MLCC를 납기 문제로 Samsung CL31B225KCHSNNE(1206)로 교체.
- 2026-12-08: 인버터 시트(board_mount/inverter/half_bridge/I_sensor) 1차 작성 → Claude 검토. STPS3H100U 구매 완료, 데이터시트 추가 → D_AUX·D_FW 발열 확인(21 §1, §5-3).
- 2026-12-08: **회로도 완료** — board_mount(최상위) + inverter×2(half_bridge×3, I_sensor×3) + power + hall + chopper. 초퍼는 TC4420 + CSD19534KCS(TO-220, 방열판), `CHOP_REQ` = GPIO62/EPWM10A, LaunchPad 헤더 1×10 ×8. ERC 0 오류/0 경고 [U-2026-12-08] (TC4420 OUT 6·7 중복 출력은 No ERC 처리). **다음: 풋프린트 정리 → PCB.**
- 2026-12-09: 회로도 수정 — 표시 LED 4개(VBUS·12V·5V·CHOPPING), R_LP5V → JP5V 점퍼, 턴오프 다이오드 제거·게이트 4.7 Ω, D_BUS STPS3H100U, TSR 출력 0.1 µF 추가, 시트 메모 계산 정정 (08 R40·R41). 문서 21·22·10·20·23 동기화.
- 2026-12-18: **납땜 완료** [U-2026-12-18]. 부품 부족으로 R32 = 180 kΩ 실장(설계 160 kΩ), R33 = 5.1 kΩ → 초퍼 문턱 ON 61.2 V로 상승 → **R38 10 kΩ → 8.06 kΩ 교체로 ON 54.66 / OFF 51.96 V 복구** [U-2026-12-18] (08 R63, 21 §5-1). 펌웨어 프로젝트용 문서는 `../output/F28P55X_Dual_Inverter_FW/`.
- 2026-12-18: 회로도 PDF 재출력 — R32 180 kΩ, R38 8.06 kΩ, 메모 `CHOP_DIV=0.0276*VBUS`, `CHOP_REF=1.47V` 반영. 이전(12-11) 출력과 비교해 바뀐 것은 이것뿐(날짜 제외). 메모의 OFF 52.2 V는 계산값 51.96 V와 0.24 V 차이 (21 §5-1).
- 다음 단계: 사용자가 20–23을 보고 Altium 회로도 작성 → PDF를 `source/`에 넣으면 Claude가 대조 검토. 그 전에 90 G 그룹 답변 필요.
