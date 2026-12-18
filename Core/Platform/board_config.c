/**
 * @file board_config.c
 * @brief 모터1/모터2 하드웨어 설정 표.
 */

#include "board_config.h"

#include "driverlib.h"

/** ACS725LLCTR-20AB: 66 mV/A, ADC 3.3 V / 4096 → 0.012207 A/count [`docs/03` §1]. */
#define BOARD_CURRENT_GAIN_A_PER_COUNT   ((3.3f / 4096.0f) / 0.066f)
/** 0 A ADC code 공칭값 (VCC/2) [`docs/03` §1]. */
#define BOARD_CURRENT_ZERO_COUNTS        (2048.0f)
/** VDC 분압 환산 [`docs/03` §2]. 0 V = 0 count. */
#define BOARD_VDC_GAIN_V_PER_COUNT       (0.019116f)

/** CMPSS hardware 과전류 trip [A]. 첫 시험 약 10 A (`docs/04` §2, `docs/90` Q8) [C]. */
#define BOARD_HARDWARE_OVERCURRENT_A     (10.0f)
/** 상단·하단 deadband [s]. G474 HRTIM 설정(약 0.74 µs)과 같은 수준에서 시작 [C]. 확인 필요 — scope. */
#define BOARD_DEAD_TIME_S                (750.0e-9f)
/**
 * ADC S/H 창 [SYSCLK cycle]. 30 = 200 ns [C]. M1 전류 경로는 LaunchPad TS3A27518 mux를 지나므로
 * TI 예제(12 cycle)보다 길게 잡았다 (`docs/02` §2). 확인 필요 — 0 A offset 잡음으로 비교.
 */
#define BOARD_ADC_SAMPLE_WINDOW_CYCLES   (30UL)
/** 홀 edge timeout [s] (G474 TIM2 주기와 같다). */
#define BOARD_HALL_TIMEOUT_S             (0.1f)

#define BOARD_CURRENT_SENSOR_CONFIG \
    { \
        .gain_a_per_count = { \
            .a = BOARD_CURRENT_GAIN_A_PER_COUNT, \
            .b = BOARD_CURRENT_GAIN_A_PER_COUNT, \
            .c = BOARD_CURRENT_GAIN_A_PER_COUNT, \
        }, \
        .settling_sample_count = 128UL, \
        .averaging_sample_count = 2048UL, \
        .minimum_offset_counts = 1536.0f, \
        .maximum_offset_counts = 2560.0f, \
    }

const board_motor_config_t board_motor_config[BOARD_MOTOR_COUNT] = {
    /* ---------------- 모터1 ---------------- */
    {
        .adc = {
            .phase_a = { ADCA_BASE, ADCARESULT_BASE, (uint16_t)ADC_CH_ADCIN2 },  /* M1 IU, A2 */
            .phase_b = { ADCB_BASE, ADCBRESULT_BASE, (uint16_t)ADC_CH_ADCIN3 },  /* M1 IV, B3 */
            .phase_c = { ADCC_BASE, ADCCRESULT_BASE, (uint16_t)ADC_CH_ADCIN1 },  /* M1 IW, C1 */
            .dc_link = { ADCD_BASE, ADCDRESULT_BASE, (uint16_t)ADC_CH_ADCIN14 }, /* VDC1, D14 */
            .soc_number = (uint16_t)ADC_SOC_NUMBER0,
            .trigger = (uint16_t)ADC_TRIGGER_EPWM1_SOCA,
            .interrupt_number = (uint16_t)ADC_INT_NUMBER1,
            .interrupt_adc_base = ADCA_BASE,          /* INT_ADCA1 (PIE 1.1) */
            .sample_window_cycles = BOARD_ADC_SAMPLE_WINDOW_CYCLES,
        },
        .pwm = {
            .phase_a = { EPWM1_BASE, 0UL, 1UL, GPIO_0_EPWM1_A, GPIO_1_EPWM1_B },
            .phase_b = { EPWM2_BASE, 2UL, 3UL, GPIO_2_EPWM2_A, GPIO_3_EPWM2_B },
            .phase_c = { EPWM6_BASE, 10UL, 11UL, GPIO_10_EPWM6_A, GPIO_11_EPWM6_B },
            .comparator = {
                {   /* M1 IV: B3 → CMPSS3 HP/LP mux 3 */
                    CMPSS3_BASE,
                    (uint16_t)ASYSCTL_CMPHPMUX_SELECT_3,
                    (uint16_t)ASYSCTL_CMPLPMUX_SELECT_3,
                    3U,
                    (uint32_t)XBAR_EPWM_MUX04_CMPSS3_CTRIPH_OR_L,
                    XBAR_MUX04,
                },
                {   /* M1 IW: C1 → CMPSS4 HP/LP mux 2 */
                    CMPSS4_BASE,
                    (uint16_t)ASYSCTL_CMPHPMUX_SELECT_4,
                    (uint16_t)ASYSCTL_CMPLPMUX_SELECT_4,
                    2U,
                    (uint32_t)XBAR_EPWM_MUX06_CMPSS4_CTRIPH_OR_L,
                    XBAR_MUX06,
                },
            },
            .xbar_trip = (uint16_t)XBAR_TRIP4,
            .dc_trip_input = (uint16_t)EPWM_DC_TRIP_TRIPIN4,
            .tbclk_hz = BOARD_SYSCLK_HZ,
            .pwm_frequency_hz = BOARD_PWM_FREQUENCY_HZ,
            .dead_time_s = BOARD_DEAD_TIME_S,
            .is_sync_source = true,
            .carrier_phase_deg = 0.0f,
            .overcurrent_trip_a = BOARD_HARDWARE_OVERCURRENT_A,
            .current_gain_a_per_count = BOARD_CURRENT_GAIN_A_PER_COUNT,
            .current_zero_counts = BOARD_CURRENT_ZERO_COUNTS,
        },
        .hall = {
            .gpio_hall_a = 23UL,
            .gpio_hall_b = 31UL,
            .gpio_hall_c = 48UL,
            .pin_config_hall_a = GPIO_23_GPIO23,
            .pin_config_hall_b = GPIO_31_GPIO31,
            .pin_config_hall_c = GPIO_48_GPIO48,
            .sample_frequency_hz = BOARD_PWM_FREQUENCY_HZ,
            .timeout_s = BOARD_HALL_TIMEOUT_S,
        },
        .current_sensor = BOARD_CURRENT_SENSOR_CONFIG,
        .voltage_sensor = {
            .offset_counts = 0.0f,
            .gain_v_per_count = BOARD_VDC_GAIN_V_PER_COUNT,
        },
        .debug_gpio = 20UL,                     /* LaunchPad LED4 */
        .debug_pin_config = GPIO_20_GPIO20,
    },
    /* ---------------- 모터2 ---------------- */
    {
        .adc = {
            .phase_a = { ADCC_BASE, ADCCRESULT_BASE, (uint16_t)ADC_CH_ADCIN8 },  /* M2 IU, C8 */
            .phase_b = { ADCD_BASE, ADCDRESULT_BASE, (uint16_t)ADC_CH_ADCIN15 }, /* M2 IV, D15 */
            .phase_c = { ADCA_BASE, ADCARESULT_BASE, (uint16_t)ADC_CH_ADCIN12 }, /* M2 IW, A12 */
            .dc_link = { ADCB_BASE, ADCBRESULT_BASE, (uint16_t)ADC_CH_ADCIN0 },  /* VDC2, B0 */
            .soc_number = (uint16_t)ADC_SOC_NUMBER1,
            .trigger = (uint16_t)ADC_TRIGGER_EPWM7_SOCA,
            .interrupt_number = (uint16_t)ADC_INT_NUMBER2,
            .interrupt_adc_base = ADCA_BASE,          /* INT_ADCA2 (PIE 10.2) */
            .sample_window_cycles = BOARD_ADC_SAMPLE_WINDOW_CYCLES,
        },
        .pwm = {
            .phase_a = { EPWM7_BASE, 12UL, 13UL, GPIO_12_EPWM7_A, GPIO_13_EPWM7_B },
            .phase_b = { EPWM4_BASE, 6UL, 7UL, GPIO_6_EPWM4_A, GPIO_7_EPWM4_B },
            .phase_c = { EPWM5_BASE, 37UL, 35UL, GPIO_37_EPWM5_A, GPIO_35_EPWM5_B },
            .comparator = {
                {   /* M2 IV: B5/D15 → CMPSS1 HP/LP mux 5 */
                    CMPSS1_BASE,
                    (uint16_t)ASYSCTL_CMPHPMUX_SELECT_1,
                    (uint16_t)ASYSCTL_CMPLPMUX_SELECT_1,
                    5U,
                    (uint32_t)XBAR_EPWM_MUX00_CMPSS1_CTRIPH_OR_L,
                    XBAR_MUX00,
                },
                {   /* M2 IW: A12 → CMPSS2 HP/LP mux 1 (TI 예제의 0은 오류, `docs/02` §3) */
                    CMPSS2_BASE,
                    (uint16_t)ASYSCTL_CMPHPMUX_SELECT_2,
                    (uint16_t)ASYSCTL_CMPLPMUX_SELECT_2,
                    1U,
                    (uint32_t)XBAR_EPWM_MUX02_CMPSS2_CTRIPH_OR_L,
                    XBAR_MUX02,
                },
            },
            .xbar_trip = (uint16_t)XBAR_TRIP5,
            .dc_trip_input = (uint16_t)EPWM_DC_TRIP_TRIPIN5,
            .tbclk_hz = BOARD_SYSCLK_HZ,
            .pwm_frequency_hz = BOARD_PWM_FREQUENCY_HZ,
            .dead_time_s = BOARD_DEAD_TIME_S,
            .is_sync_source = false,
            /* M1과 180° 어긋나게 해 두 모터의 ADC ISR을 25 µs 간격으로 나눈다 [C] (`docs/90` Q5). */
            .carrier_phase_deg = 180.0f,
            .overcurrent_trip_a = BOARD_HARDWARE_OVERCURRENT_A,
            .current_gain_a_per_count = BOARD_CURRENT_GAIN_A_PER_COUNT,
            .current_zero_counts = BOARD_CURRENT_ZERO_COUNTS,
        },
        .hall = {
            .gpio_hall_a = 63UL,
            .gpio_hall_b = 16UL,
            .gpio_hall_c = 55UL,
            .pin_config_hall_a = GPIO_63_GPIO63,
            .pin_config_hall_b = GPIO_16_GPIO16,
            .pin_config_hall_c = GPIO_55_GPIO55,
            .sample_frequency_hz = BOARD_PWM_FREQUENCY_HZ,
            .timeout_s = BOARD_HALL_TIMEOUT_S,
        },
        .current_sensor = BOARD_CURRENT_SENSOR_CONFIG,
        .voltage_sensor = {
            .offset_counts = 0.0f,
            .gain_v_per_count = BOARD_VDC_GAIN_V_PER_COUNT,
        },
        .debug_gpio = 21UL,                     /* LaunchPad LED5 */
        .debug_pin_config = GPIO_21_GPIO21,
    },
};

static void board_init_input(uint32_t gpio, uint32_t pin_config)
{
    GPIO_setPinConfig(pin_config);
    GPIO_setDirectionMode(gpio, GPIO_DIR_MODE_IN);
    GPIO_setPadConfig(gpio, GPIO_PIN_TYPE_STD);
}

void board_init_misc_pins(void)
{
    uint16_t index;

    board_init_input(62UL, GPIO_62_GPIO62); /* CHOP_REQ: 아직 software 초퍼 제어 없음 */
    board_init_input(22UL, GPIO_22_GPIO22); /* CHOP_STAT */

    for (index = 0U; index < BOARD_MOTOR_COUNT; ++index) {
        const uint32_t gpio = board_motor_config[index].debug_gpio;

        GPIO_writePin(gpio, 0UL);
        GPIO_setPinConfig(board_motor_config[index].debug_pin_config);
        GPIO_setPadConfig(gpio, GPIO_PIN_TYPE_STD);
        GPIO_setDirectionMode(gpio, GPIO_DIR_MODE_OUT);
    }
}
