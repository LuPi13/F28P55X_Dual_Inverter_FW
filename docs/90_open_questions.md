# 90. 미해결 질문 (펌웨어)

> 답을 받으면 해당 문서에 `[U-날짜]`로 옮기고 여기서 지운다. 영향이 큰 것부터.

## A. 시작 전에 정할 것

- **Q2 G474 저장소와의 관계**: 별도 저장소로 계속 / 공용 Algorithm·Control 계층 공유. 로컬·원격 저장소는 정해짐 → `README.md` "저장소".
- **Q3 홀 입력 캡처 방식** (eCAP 2개뿐, `02` §4)
  - (a) fast ISR(20 kHz)에서 GPIO 6개를 읽음 → 에지 시각 분해능 50 µs. 3000 rpm에서 홀 에지 간격 약 833 µs라 속도 추정 오차가 수 % (추정).
  - (b) GPIO 외부 인터럽트(XINT1–5, Input X-BAR 경유 [DL `xbar.h`]) + 타이머 타임스탬프 → 5개라 6선에 하나 모자람.
  - (c) CLB로 모터별 홀 3선을 XOR → eCAP1(M1)·eCAP2(M2)로 모든 에지 타임스탬프 (가능 여부 확인 필요).
  - 추천 [C]: 처음엔 (a)로 동작 확인, 저속 정밀도가 부족하면 (c).
  - **코드 잠정 [C]**: (a)로 구현 (`Core/Platform/hall_driver.c`, `05` §6.3).

## B. 하드웨어 동작 설정

- **Q4 ePWM 클럭과 데드밴드**: F28P55x의 EPWMCLK·TBCLK 분주(`HSPCLKDIV`·`CLKDIV` 리셋값 포함)를 확인해 20 kHz up-down 주기 값을 정한다 (TBCLK 150 MHz면 3750, 75 MHz면 1875). 데드밴드 초기값 — G474는 약 0.74 µs(추정), TI 예제는 60 count. ISC019N08NM7 + 4.7 Ω 기준으로 오실로스코프 측정 후 확정.
  - **코드 잠정 [C]**: TBCLK = 150 MHz 가정(`EPWM_setClockPrescaler(/1, /1)`로 명시) → TBPRD 3750, 데드밴드 750 ns(113 count). F28P55x `PERCLKDIVSEL`에 EPWMCLKDIV가 없어 EPWMCLK = SYSCLK로 봤다 (확인 필요 — scope로 주기 50 µs 확인).
- **Q5 두 모터의 캐리어 위상과 ISR 구조**: (a) 같은 위상, 한 ISR에서 두 모터 처리 / (b) 180° 엇갈림, ISR 두 개. (b)는 공유 버스 리플 감소에 유리하다(추정) [HW-08 R57 (8)]. ADC 모듈을 두 모터가 나눠 쓰므로(`02` §2) SOC 충돌도 같이 정한다.
  - **코드 잠정 [C]**: (b). M2 carrier 180°, ISR 두 개(M1 `INT_ADCA1`, M2 `INT_ADCA2`), 각 ADC에서 M1 = SOC0 / M2 = SOC1. 위상은 `board_config.c`의 `carrier_phase_deg` 하나로 바꿀 수 있다.
- **Q6 디버그 정지 시 ePWM 동작**: 에뮬레이션 모드(STOP_AFTER_NEXT_TB / STOP_AFTER_FULL_CYCLE / FREE_RUN)와 운용 규칙 (`04` §5).
  - **코드 잠정 [C]**: FREE_RUN + TZ6(CBC6) trip — TI 예제가 "Emulator Stop"으로 쓰는 신호 [TI-EX `hal.c` HAL_setupMotorFaultProtection]. 정지 중 출력 Low, counter·ADC trigger는 계속. TZ6 = emulation stop인지 TRM으로 확인 필요 → `07` §6.2 시험.

## C. 보호 문턱

- **Q7 소프트웨어 버스 과전압 trip / 해제**: 하드웨어 KB 제안 60 V, G474는 58 V / 54 V. 초퍼 ON이 최악 약 56.3 V, 전해 63 V (`04` §2).
  - **코드 잠정 [C]**: G474 값 58 V / 54 V (`main.c`).
- **Q8 과전류 문턱**: CMPSS(V·W상)와 소프트웨어(U상) 초기값 — 첫 시험 약 10 A, 최종 약 18 A? (`04` §3). I²t·정지 전류 제한 값.
  - **코드 잠정 [C]**: CMPSS ±10 A (`board_config.c`), software 9.5 A trip / 1.0 A clear (`main.c`), 전류 지령 ±5 A (G474 기본값).
- **Q9 펌웨어 초퍼**: `CHOP_REQ`를 쓸지, 쓴다면 문턱(하드웨어 54.66 V보다 아래?)과 방식(히스테리시스 / 버스 전압 비례 듀티), 저항 평균 전력 한계.

## D. 구조·통신

- **Q10 CPU 분담**: 모터 1개 FOC cycles 측정(`07` 2단계) 후 CLA 사용 여부.
- **Q11 CANopen 구성**: 모터 2개를 노드 하나(CiA 402 다축)로 / 노드 두 개로. 노드 ID·비트레이트.
- **Q12 파라미터 저장**: G474의 Flash 레코드 형식을 유지할지(16비트 char 때문에 직렬화 재작성 필요, `05` §3).

## E. as-built 확인 (하드웨어)

- **Q13** 실장 여부·값: 버스 MLCC 레그당 개수, DC 링크 전해 개수, C1/C5, C46, 홀 RC C(1 nF?) (`01` §3).
