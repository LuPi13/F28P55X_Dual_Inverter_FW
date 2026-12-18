# 01. TI C2000 입문 — STM32 경험자 기준

> 이 문서의 개념 설명은 Claude의 일반 지식 `[C]`이다. 수치·핀은 02·03·04 문서의 출처 태그를 따른다.

## 1. 도구 체인 (STM32 대응)

| TI | 역할 | STM32에서는 |
|---|---|---|
| **Code Composer Studio (CCS)** | IDE + 컴파일러 + 디버거. 로컬 `C:\ti\ccs2110` | STM32CubeIDE |
| **C2000Ware** | 칩 지원 패키지: driverlib(HAL 비슷), 레지스터 헤더, 기본 예제. 로컬 26.02 | STM32Cube 펌웨어 패키지(HAL/LL) |
| **MotorControl SDK (MCSDK)** | 모터 제어 라이브러리(FOC, 관측기, FAST)와 레퍼런스 예제(`solutions/`). 로컬 6.00 | X-CUBE-MCSDK |
| **SysConfig** | 핀·주변장치 GUI 설정, 코드 생성 (`*.syscfg`) | CubeMX |
| **XDS110** | LaunchPad에 달린 디버그 프로브 (USB) | ST-LINK |
| **projectspec** | CCS로 예제를 가져오는 프로젝트 정의 파일. `File → Import Projects`로 연다 | `.ioc` + 프로젝트 템플릿 |

## 2. 주변장치 용어 대응

| C2000 | 하는 일 | STM32 대응 |
|---|---|---|
| **ePWM** (EPWMx) | PWM 모듈 1개 = 하프브리지 1레그(A/B 두 출력). 데드밴드(DB), 트립존(TZ), ADC 트리거(SOCA/SOCB) 내장. 3상 = ePWM 3개 | TIM1/TIM8 채널 + BDTR |
| **HRPWM** | ePWM의 고분해능 확장 | HRTIM |
| **ADC (A~E)** | 12비트 ADC 여러 개. 변환 단위를 **SOC**(Start-Of-Conversion)라 부르고, SOC마다 채널·트리거·샘플시간을 지정 | ADC + injected 채널 |
| **PPB** | ADC 후처리 블록: 오프셋 빼기, 한계 비교 | ADC offset/AWD |
| **CMPSS** | 비교기 + 내부 DAC 쌍(H/L). 과전류를 ePWM 트립으로 바로 연결 | COMP + DAC |
| **PGA** | 내장 프로그래머블 이득 증폭기 | OPAMP(PGA 모드) |
| **X-BAR** | 신호 배선반: GPIO·비교기 출력을 ePWM 트립·인터럽트로 라우팅 | (EXTI + 트리거 매핑) |
| **eQEP** | 인코더(A/B/Index) 디코더 | TIM 엔코더 모드 |
| **CLA** | 부동소수점 보조 CPU. 제어 루프를 메인 CPU와 병렬 실행 | (해당 없음) |
| **TMU** | 삼각함수 가속 명령 | CORDIC |
| **GPIO mux** | 핀마다 기능 번호 선택 (`GPIO_0_EPWM1_A` 같은 매크로) | Alternate Function |
| **XRSn** | 리셋 핀 (active low) | NRST |

## 3. F28P55x를 처음 돌리는 순서 (예제 기준)

1. LaunchPad를 USB로 PC에 연결 → CCS에서 XDS110 인식 확인.
2. C2000Ware의 LaunchPad 데모(`driverlib/f28p55x/examples/launchxl_f28p55x/CCS/launchxl_ex1_f28p55x_demo.projectspec`)로 LED 깜빡임부터 확인.
3. 모터 예제는 **build level**(증분 빌드)로 단계별 확인한다. 듀얼 예제의 단계 [TI-EX `include/dual_axis_servo_drive_settings.h`]:
   - LEVEL1: SVGEN·PWM 생성만 (모터 없이 오실로스코프로 PWM 확인)
   - LEVEL2: ADC, Park/Clarke, 전류 오프셋 보정
   - LEVEL3: 전류(토크) 폐루프
   - LEVEL4: 속도 루프
   - LEVEL5: 위치 루프
   - LEVEL6: SFRA(주파수 응답 측정)로 대역폭 확인
4. CCS의 Expressions 창에 변수 목록(`debug/*_vars.txt`)을 불러와 실행 중에 값을 바꾸며 진행한다.

## 4. 이 프로젝트에서 알아 둘 C2000 특성

- ADC 입력 범위는 0–3.3 V (예제는 내부 3.3 V 레퍼런스 사용 [TI-EX `source/dual_axis_servo_drive_hal.c:567`]). 전류 센서 출력은 1.65 V 중심 양방향이 기본 [C].
- 한 ADC에 여러 채널이 붙어 있어서(예: `ADCINA2/B6/C9`) **같은 핀을 여러 ADC가 읽을 수 있다.** 모터1·모터2 전류를 서로 다른 ADC에 나눠 동시에 샘플링하는 것이 핀 배치의 핵심이다 → 04.
- 부트 모드 핀이 BoosterPack 헤더에 나와 있다 (GPIO24 = BOOT1, GPIO32 = BOOT2 [TI-PIN]). 인버터 보드가 리셋 순간 이 핀을 끌어당기면 부팅이 바뀔 수 있다 → 08 R3.
