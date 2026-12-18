/**
 * @file main.c
 * @brief F28P55X 듀얼 인버터 펌웨어 진입점: 모터 두 대의 객체 연결, 인터럽트, main loop.
 *
 * 실행 구조 (G474 펌웨어와 같은 계층):
 * - 모터별 ADC ISR (20 kHz): 홀 sampling → App fast loop 하나. M1 = INT_ADCA1(PIE 1.1),
 *   M2 = INT_ADCA2(PIE 10.2). 두 모터 carrier가 180° 어긋나 ISR이 25 µs 간격으로 번갈아 온다.
 * - CPU Timer1 ISR (1 kHz, INT13): 두 모터의 App scheduler tick. ADC ISR이 이 ISR을 선점할 수 있게
 *   PIE group 1, 10만 다시 연다 (G474에서 SysTick이 ADC IRQ보다 낮은 우선순위였던 것과 같다).
 * - main loop: App drive 상태기계와 debugger command source.
 *
 * 디버거(CCS Expressions)에서 볼 것: `motor1`, `motor2`의 `debug_observer.snapshot`,
 * `command_source`(start/stop/mode/지령/fault clear), `app.drive_state`, ISR 시간 통계.
 */

#include <stdbool.h>
#include <stdint.h>

#include "driverlib.h"
#include "device.h"

#include "app.h"
#include "board_config.h"
#include "cordic_driver.h"
#include "cycle_counter_driver.h"
#include "drive_debug_command_source.h"
#include "drive_debug_observer.h"
#include "drive_parameters.h"
#include "motor_config.h"
#include "sensorless_config.h"

/** Software 상전류 trip / 해제 [A]. G474와 같은 시작값 (`docs/90` Q8) [C]. */
#define MAIN_PHASE_CURRENT_TRIP_ABS_A        (9.5f)
#define MAIN_PHASE_CURRENT_CLEAR_ABS_A       (1.0f)
/** DC-link 과전압 trip / 해제 [V]. 이 보드 값은 미정 (`docs/90` Q7) → G474 값으로 시작 [C]. */
#define MAIN_DC_LINK_OVERVOLTAGE_TRIP_V      (58.0f)
#define MAIN_DC_LINK_OVERVOLTAGE_CLEAR_V     (54.0f)

/** 1 kHz speed/scheduler 주기 [s]. */
#define MAIN_SPEED_LOOP_PERIOD_S             (0.001f)
/** Debug snapshot 주파수 [Hz]. */
#define MAIN_DEBUG_SNAPSHOT_FREQUENCY_HZ     (1000UL)

/** Offset 보정 timeout: (128 + 2048) sample / 20 kHz = 109 ms + 여유 50 ms. */
#define MAIN_CURRENT_OFFSET_TIMEOUT_MS       (159UL)
/** 정상 정지 PWM-off 기계각속도 [rad/s] (500 rpm) [G474 `main.c`]. */
#define MAIN_SPEED_STOP_OMEGA_M_THRESHOLD_RAD_S (52.3598785f)
#define MAIN_SPEED_STOP_DWELL_MS             (10UL)

/**
 * ADC ISR 하나가 지켜야 할 시간 [SYSCLK cycle]. 다른 모터 ISR이 25 µs 뒤에 오므로 그 안에
 * 끝나야 한다 = 3750 cycle.
 */
#define MAIN_FAST_LOOP_DEADLINE_CYCLES       (3750UL)

/**
 * @brief 모터 한 대를 구성하는 모든 객체. 같은 코드를 두 instance에 돌린다.
 */
typedef struct {
    const board_motor_config_t *board; /**< 이 모터의 하드웨어 설정 표. */
    hall_driver_t hall_driver;
    hall_decoder_t hall_decoder;
    hall_estimator_t hall_estimator;
    eemf_observer_t sensorless_observer;
    pll_t sensorless_pll;
    pll_lock_detector_t sensorless_pll_lock;
    pll_reseed_monitor_t sensorless_pll_reseed;
    rotor_feedback_selector_t rotor_feedback_selector;
    drive_parameters_t drive_parameters;
    motor_control_config_t motor_control_config;
    motor_control_t motor_control;
    adc_driver_t adc_driver;
    current_sensor_t current_sensor;
    voltage_sensor_t voltage_sensor;
    pwm_driver_t pwm_driver;
    fault_manager_t fault_manager;
    app_t app;
    drive_debug_observer_t debug_observer;
    drive_debug_command_source_t command_source;
    volatile uint32_t isr_cycles;          /**< 마지막 ADC ISR 실행 시간 [cycle]. */
    volatile uint32_t isr_cycles_max;      /**< ADC ISR 실행 시간 최대값 [cycle]. 0을 써서 초기화. */
    volatile uint32_t isr_deadline_miss_count; /**< 3750 cycle을 넘긴 횟수. */
    volatile uint32_t isr_count;           /**< ADC ISR 누적 횟수. */
} main_motor_t;

/** 모터1 (CCS Expressions에서 이 이름으로 본다). */
main_motor_t motor1;
/** 모터2. */
main_motor_t motor2;

/** 1 kHz scheduler tick 누적 횟수. */
volatile uint32_t main_scheduler_tick_count;
/** 초기화 실패 위치 (0 = 성공). 실패하면 PWM은 OST로 꺼진 채 멈춘다. */
volatile uint16_t main_init_error_code;

static void main_halt_on_error(uint16_t error_code)
{
    main_init_error_code = error_code;
    if (motor1.pwm_driver.is_initialized) {
        (void)pwm_driver_disable(&motor1.pwm_driver);
    }
    if (motor2.pwm_driver.is_initialized) {
        (void)pwm_driver_disable(&motor2.pwm_driver);
    }
    DINT;
    for (;;) {
    }
}

/**
 * @brief 제어 객체(홀 처리, observer, motor control, 센서, fault manager)를 초기화한다.
 */
static void main_init_control_objects(main_motor_t *motor, uint16_t error_base)
{
    const float sampling_period_s = 1.0f / BOARD_PWM_FREQUENCY_HZ;
    const fault_manager_config_t fault_config = {
        .phase_current_trip_abs_a = MAIN_PHASE_CURRENT_TRIP_ABS_A,
        .phase_current_clear_abs_a = MAIN_PHASE_CURRENT_CLEAR_ABS_A,
        .dc_link_overvoltage_trip_v = MAIN_DC_LINK_OVERVOLTAGE_TRIP_V,
        .dc_link_overvoltage_clear_v = MAIN_DC_LINK_OVERVOLTAGE_CLEAR_V,
    };

    if (hall_decoder_init(&motor->hall_decoder, &motor_config_hall_profile) !=
        HALL_DECODER_STATUS_OK) {
        main_halt_on_error(error_base + 1U);
    }
    if (hall_estimator_init(&motor->hall_estimator) != HALL_ESTIMATOR_STATUS_OK) {
        main_halt_on_error(error_base + 2U);
    }
    if (eemf_observer_init(&motor->sensorless_observer, &sensorless_config_eemf_observer) !=
        EEMF_OBSERVER_STATUS_OK) {
        main_halt_on_error(error_base + 3U);
    }
    if (pll_init(&motor->sensorless_pll, &sensorless_config_pll) != PLL_STATUS_OK) {
        main_halt_on_error(error_base + 4U);
    }
    if (pll_lock_detector_init(&motor->sensorless_pll_lock, &sensorless_config_pll_lock) !=
        PLL_STATUS_OK) {
        main_halt_on_error(error_base + 5U);
    }
    if (pll_reseed_monitor_init(&motor->sensorless_pll_reseed, &sensorless_config_pll_reseed) !=
        PLL_STATUS_OK) {
        main_halt_on_error(error_base + 6U);
    }
    if (rotor_feedback_selector_init(
            &motor->rotor_feedback_selector,
            &sensorless_config_rotor_feedback_selector) != ROTOR_FEEDBACK_SELECTOR_STATUS_OK) {
        main_halt_on_error(error_base + 7U);
    }

    drive_parameters_get_defaults(&motor->drive_parameters);
    if (!drive_parameters_build_motor_control_config(
            &motor->drive_parameters,
            sampling_period_s,
            MAIN_SPEED_LOOP_PERIOD_S,
            &motor->motor_control_config)) {
        main_halt_on_error(error_base + 8U);
    }
    if (motor_control_init(&motor->motor_control, &motor->motor_control_config) !=
        MOTOR_CONTROL_STATUS_OK) {
        main_halt_on_error(error_base + 9U);
    }

    if (current_sensor_init(&motor->current_sensor, &motor->board->current_sensor) !=
        CURRENT_SENSOR_STATUS_OK) {
        main_halt_on_error(error_base + 10U);
    }
    if (voltage_sensor_init(&motor->voltage_sensor, &motor->board->voltage_sensor) !=
        VOLTAGE_SENSOR_STATUS_OK) {
        main_halt_on_error(error_base + 11U);
    }
    if (fault_manager_init(&motor->fault_manager, &fault_config) != FAULT_MANAGER_STATUS_OK) {
        main_halt_on_error(error_base + 12U);
    }
}

/**
 * @brief 하드웨어 driver(ADC, 홀, PWM)를 초기화한다. ePWM time base는 아직 멈춰 있다.
 */
static void main_init_platform(main_motor_t *motor, uint16_t error_base)
{
    if (adc_driver_init(&motor->adc_driver, &motor->board->adc) != ADC_DRIVER_STATUS_OK) {
        main_halt_on_error(error_base + 20U);
    }
    if (hall_driver_init(&motor->hall_driver, &motor->board->hall) != HALL_DRIVER_STATUS_OK) {
        main_halt_on_error(error_base + 21U);
    }
    if (hall_driver_start(&motor->hall_driver) != HALL_DRIVER_STATUS_OK) {
        main_halt_on_error(error_base + 22U);
    }
    if (pwm_driver_init(&motor->pwm_driver, &motor->board->pwm) != PWM_DRIVER_STATUS_OK) {
        main_halt_on_error(error_base + 23U);
    }
}

/**
 * @brief App과 debugger 도구를 초기화한다.
 */
static void main_init_app(main_motor_t *motor, uint16_t error_base)
{
    const app_config_t app_config = {
        .adc_driver = &motor->adc_driver,
        .current_sensor = &motor->current_sensor,
        .voltage_sensor = &motor->voltage_sensor,
        .pwm_driver = &motor->pwm_driver,
        .fault_manager = &motor->fault_manager,
        .hall_driver = &motor->hall_driver,
        .hall_decoder = &motor->hall_decoder,
        .hall_estimator = &motor->hall_estimator,
        .motor_control = &motor->motor_control,
        .sensorless_observer = &motor->sensorless_observer,
        .sensorless_pll = &motor->sensorless_pll,
        .sensorless_pll_lock = &motor->sensorless_pll_lock,
        .sensorless_pll_reseed = &motor->sensorless_pll_reseed,
        .rotor_feedback_selector = &motor->rotor_feedback_selector,
        .fast_loop_profile = NULL,
        .motor_control_profile = NULL,
        .debug_observer = &motor->debug_observer,
        .cycle_counter_reader = cycle_counter_driver_read,
        .sampling_period_s = 1.0f / BOARD_PWM_FREQUENCY_HZ,
        .speed_loop_period_s = MAIN_SPEED_LOOP_PERIOD_S,
        .current_offset_calibration_timeout_ms = MAIN_CURRENT_OFFSET_TIMEOUT_MS,
        .speed_stop_omega_m_threshold_rad_s = MAIN_SPEED_STOP_OMEGA_M_THRESHOLD_RAD_S,
        .speed_stop_dwell_ms = MAIN_SPEED_STOP_DWELL_MS,
        .initial_voltage_angle_rad = 0.0f,
        .is_sensorless_angle_enabled_at_init = true,
    };

    if (!drive_debug_observer_init(
            &motor->debug_observer,
            BOARD_FAST_LOOP_FREQUENCY_HZ,
            MAIN_DEBUG_SNAPSHOT_FREQUENCY_HZ)) {
        main_halt_on_error(error_base + 30U);
    }
    if (app_init(&motor->app, &app_config) != APP_STATUS_OK) {
        main_halt_on_error(error_base + 31U);
    }
    drive_debug_command_source_init(&motor->command_source);
    if (adc_driver_start(&motor->adc_driver) != ADC_DRIVER_STATUS_OK) {
        main_halt_on_error(error_base + 32U);
    }
}

/**
 * @brief 모터 하나의 ADC fast loop. 두 ISR이 같은 함수를 부른다.
 */
static inline void main_run_fast_loop(main_motor_t *motor)
{
    const uint32_t start_cycles = cycle_counter_driver_read();
    uint32_t elapsed_cycles;

    GPIO_writePin(motor->board->debug_gpio, 1UL);

    hall_driver_sample_fast(&motor->hall_driver);
    if ((motor->app.mode == APP_MODE_CURRENT) || (motor->app.mode == APP_MODE_SPEED)) {
        (void)app_motor_current_fast_loop_drive_fast(&motor->app);
    } else {
        app_fast_loop_output_t output;

        (void)app_motor_fast_loop_fast(&motor->app, &output);
    }
    /* App이 결과를 읽지 못한 주기에도 다음 인터럽트가 오도록 flag를 지운다. */
    adc_driver_clear_interrupt_fast(&motor->adc_driver);

    GPIO_writePin(motor->board->debug_gpio, 0UL);

    elapsed_cycles = cycle_counter_driver_read() - start_cycles;
    motor->isr_cycles = elapsed_cycles;
    if (elapsed_cycles > motor->isr_cycles_max) {
        motor->isr_cycles_max = elapsed_cycles;
    }
    if (elapsed_cycles >= MAIN_FAST_LOOP_DEADLINE_CYCLES) {
        ++motor->isr_deadline_miss_count;
    }
    ++motor->isr_count;
}

/** 모터1 ADC ISR (ADCA INT1, EOC0). */
static __interrupt void main_motor1_adc_isr(void)
{
    main_run_fast_loop(&motor1);
    Interrupt_clearACKGroup(INTERRUPT_ACK_GROUP1);
}

/** 모터2 ADC ISR (ADCA INT2, EOC1). */
static __interrupt void main_motor2_adc_isr(void)
{
    main_run_fast_loop(&motor2);
    Interrupt_clearACKGroup(INTERRUPT_ACK_GROUP10);
}

/** 1 kHz scheduler ISR (CPU Timer1, INT13). ADC ISR(group 1, 10)이 선점할 수 있다. */
static __interrupt void main_scheduler_isr(void)
{
    IER = INTERRUPT_CPU_INT1 | INTERRUPT_CPU_INT10;
    __asm(" NOP");
    EINT;

    ++main_scheduler_tick_count;
    if (motor1.app.is_initialized) {
        app_drive_scheduler_tick(&motor1.app);
    }
    if (motor2.app.is_initialized) {
        app_drive_scheduler_tick(&motor2.app);
    }

    DINT;
    /* IER는 ISR 복귀 때 진입 전 값으로 자동 복원된다. */
}

static void main_init_scheduler_timer(void)
{
    CPUTimer_stopTimer(CPUTIMER1_BASE);
    CPUTimer_setPreScaler(CPUTIMER1_BASE, 0U);
    CPUTimer_setPeriod(
        CPUTIMER1_BASE,
        (uint32_t)(BOARD_SYSCLK_HZ * MAIN_SPEED_LOOP_PERIOD_S) - 1UL
    );
    CPUTimer_setEmulationMode(CPUTIMER1_BASE, CPUTIMER_EMULATIONMODE_STOPAFTERNEXTDECREMENT);
    CPUTimer_reloadTimerCounter(CPUTIMER1_BASE);
    CPUTimer_enableInterrupt(CPUTIMER1_BASE);
}

void main(void)
{
    Device_init();
    Device_initGPIO();
    Interrupt_initModule();
    Interrupt_initVectorTable();

    motor1.board = &board_motor_config[BOARD_MOTOR_1];
    motor2.board = &board_motor_config[BOARD_MOTOR_2];

    board_init_misc_pins();
    (void)cycle_counter_driver_init();
    (void)cordic_driver_init();

    /* ePWM 설정 중에는 time base를 멈춰 두고, 모두 끝난 뒤 한꺼번에 시작해 sync를 맞춘다. */
    pwm_driver_stop_time_base();
    adc_driver_init_common();

    main_init_control_objects(&motor1, 100U);
    main_init_control_objects(&motor2, 200U);
    main_init_platform(&motor1, 100U);
    main_init_platform(&motor2, 200U);
    main_init_app(&motor1, 100U);
    main_init_app(&motor2, 200U);

    Interrupt_register(INT_ADCA1, &main_motor1_adc_isr);
    Interrupt_register(INT_ADCA2, &main_motor2_adc_isr);
    Interrupt_register(INT_TIMER1, &main_scheduler_isr);
    Interrupt_enable(INT_ADCA1);
    Interrupt_enable(INT_ADCA2);
    Interrupt_enable(INT_TIMER1);
    main_init_scheduler_timer();

    /* 출력은 OST로 꺼진 채 counter와 ADC trigger만 시작한다. */
    pwm_driver_start_time_base();
    CPUTimer_startTimer(CPUTIMER1_BASE);

    EINT;
    ERTM;

    /* PWM을 끈 채 ADC fast loop가 무전류 offset을 모은다 → READY. */
    if (app_drive_start(&motor1.app) != APP_STATUS_OK) {
        main_halt_on_error(100U + 40U);
    }
    if (app_drive_start(&motor2.app) != APP_STATUS_OK) {
        main_halt_on_error(200U + 40U);
    }

    for (;;) {
        (void)app_drive_update(&motor1.app);
        drive_debug_command_source_update(&motor1.command_source, &motor1.app);
        (void)app_drive_update(&motor2.app);
        drive_debug_command_source_update(&motor2.command_source, &motor2.app);
    }
}
