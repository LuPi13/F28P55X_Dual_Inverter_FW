/**
 * @file pwm_driver.c
 * @brief ePWM + CMPSS trip 기반 3상 PWM driver 구현.
 */

#include "pwm_driver.h"

#include <stddef.h>

#include "device.h"
#include "driverlib.h"

#define PWM_DRIVER_PHASE_COUNT       (3U)
#define PWM_DRIVER_COMPARATOR_COUNT  (2U)
#define PWM_DRIVER_DAC_MAX_COUNTS    (4095.0f)

/**
 * Sync 펄스가 slave ePWM에 도착해 TBPHS가 load되기까지의 지연 [TBCLK]. TI 듀얼 예제가 같은
 * device에서 쓰는 보정값이다 [TI-EX `hal.c` HAL_setupMotorPWMs]. 확인 필요 — scope 측정.
 */
#define PWM_DRIVER_SYNC_DELAY_COUNTS (2U)

/** CMPSS digital filter: prescale 20, window 30, threshold 18 [TI-EX `hal.c` HAL_setupCMPSS]. */
#define PWM_DRIVER_CMPSS_FILTER_PRESCALE   (20UL)
#define PWM_DRIVER_CMPSS_FILTER_WINDOW     (30UL)
#define PWM_DRIVER_CMPSS_FILTER_THRESHOLD  (18UL)
/** CMPSS hysteresis 설정값 (2 = typical의 2배) [TI-EX]. */
#define PWM_DRIVER_CMPSS_HYSTERESIS        (2U)

static float pwm_driver_round(float value)
{
    return (float)(int32_t)(value + 0.5f);
}

void pwm_driver_stop_time_base(void)
{
    SysCtl_disablePeripheral(SYSCTL_PERIPH_CLK_TBCLKSYNC);
}

void pwm_driver_start_time_base(void)
{
    SysCtl_enablePeripheral(SYSCTL_PERIPH_CLK_TBCLKSYNC);
}

static void pwm_driver_force_trip(const pwm_driver_t *self)
{
    uint16_t index;

    for (index = 0U; index < PWM_DRIVER_PHASE_COUNT; ++index) {
        EPWM_forceTripZoneEvent(self->epwm_base[index], EPWM_TZ_FORCE_EVENT_OST);
    }
}

static bool pwm_driver_is_comparator_tripping(const pwm_driver_t *self)
{
    uint16_t index;

    for (index = 0U; index < PWM_DRIVER_COMPARATOR_COUNT; ++index) {
        if ((CMPSS_getStatus(self->config.comparator[index].cmpss_base) &
             (CMPSS_STS_HI_FILTOUT | CMPSS_STS_LO_FILTOUT)) != 0U) {
            return true;
        }
    }
    return false;
}

static void pwm_driver_clear_comparator_latches(const pwm_driver_t *self)
{
    uint16_t index;

    for (index = 0U; index < PWM_DRIVER_COMPARATOR_COUNT; ++index) {
        CMPSS_clearFilterLatchHigh(self->config.comparator[index].cmpss_base);
        CMPSS_clearFilterLatchLow(self->config.comparator[index].cmpss_base);
    }
}

/**
 * @brief Carrier 위상 [deg]를 sync 순간의 TBCTR load 값과 방향으로 바꾼다.
 *
 * Up-down carrier 한 주기는 2 x TBPRD count다. 위상 φ의 위치 p = φ/360 x 2 x TBPRD가
 * TBPRD 이하면 올라가는 중, 넘으면 내려가는 중이다. Sync 지연만큼 진행 방향으로 보정한다.
 */
static void pwm_driver_compute_sync_phase(
    float phase_deg,
    uint16_t period_counts,
    uint16_t *phase_counts,
    EPWM_SyncCountMode *count_mode
)
{
    const float full_counts = 2.0f * (float)period_counts;
    float position = pwm_driver_round((phase_deg / 360.0f) * full_counts);
    uint32_t value;

    if (position >= full_counts) {
        position -= full_counts;
    }

    if (position <= (float)period_counts) {
        value = (uint32_t)position + PWM_DRIVER_SYNC_DELAY_COUNTS;
        if (value > period_counts) {
            value = period_counts;
        }
        *count_mode = EPWM_COUNT_MODE_UP_AFTER_SYNC;
    } else {
        value = (uint32_t)(full_counts - position);
        value = (value > PWM_DRIVER_SYNC_DELAY_COUNTS) ?
            (value - PWM_DRIVER_SYNC_DELAY_COUNTS) : 0U;
        *count_mode = EPWM_COUNT_MODE_DOWN_AFTER_SYNC;
    }
    *phase_counts = (uint16_t)value;
}

static void pwm_driver_configure_phase(
    const pwm_driver_t *self,
    uint32_t base,
    bool is_sync_origin,
    uint16_t dead_time_counts
)
{
    const pwm_driver_config_t *config = &self->config;

    /* 디버거 정지 중에도 counter를 돌린다. 출력은 아래 CBC6(emulation stop) trip이 Low로 둔다. */
    EPWM_setEmulationMode(base, EPWM_EMULATION_FREE_RUN);

    /* Time base: TBCLK = EPWMCLK / 1 / 1, up-down, shadow period. */
    EPWM_setClockPrescaler(base, EPWM_CLOCK_DIVIDER_1, EPWM_HSCLOCK_DIVIDER_1);
    EPWM_setTimeBaseCounterMode(base, EPWM_COUNTER_MODE_UP_DOWN);
    EPWM_setPeriodLoadMode(base, EPWM_PERIOD_SHADOW_LOAD);
    EPWM_setTimeBasePeriod(base, self->period_counts);
    EPWM_setTimeBaseCounter(base, 0U);

    /* Sync: phase a의 ePWM이 원점이면 phase shift 없이 CTR = 0에서 sync out을 낸다.
     * 나머지는 모두 EPWM1 sync out을 받아 carrier 위상을 맞춘다. */
    if (is_sync_origin) {
        EPWM_disablePhaseShiftLoad(base);
        EPWM_setPhaseShift(base, 0U);
        EPWM_enableSyncOutPulseSource(base, EPWM_SYNC_OUT_PULSE_ON_CNTR_ZERO);
    } else {
        uint16_t phase_counts;
        EPWM_SyncCountMode count_mode;

        pwm_driver_compute_sync_phase(
            config->carrier_phase_deg,
            self->period_counts,
            &phase_counts,
            &count_mode
        );
        EPWM_setSyncInPulseSource(base, EPWM_SYNC_IN_PULSE_SRC_SYNCOUT_EPWM1);
        EPWM_setPhaseShift(base, phase_counts);
        EPWM_setCountModeAfterSync(base, count_mode);
        EPWM_enablePhaseShiftLoad(base);
    }

    /* Compare A: CTR = 0에서 shadow load. 초기 duty 50 %. */
    EPWM_setCounterCompareShadowLoadMode(
        base,
        EPWM_COUNTER_COMPARE_A,
        EPWM_COMP_LOAD_ON_CNTR_ZERO
    );
    EPWM_setCounterCompareValue(base, EPWM_COUNTER_COMPARE_A, self->period_counts / 2U);

    /* Action qualifier: 올라가며 CMPA에서 Low, 내려가며 CMPA에서 High.
     * → A는 CTR < CMPA 동안 High, duty = CMPA / TBPRD, CTR = 0이 High 구간의 가운데. */
    EPWM_setActionQualifierActionComplete(
        base,
        EPWM_AQ_OUTPUT_A,
        (EPWM_ActionQualifierEventAction)(EPWM_AQ_OUTPUT_LOW_UP_CMPA |
                                          EPWM_AQ_OUTPUT_HIGH_DOWN_CMPA)
    );

    /* Deadband AHC: A = RED(A), B = FED(A) 반전 [TI-EX]. */
    EPWM_setDeadBandCounterClock(base, EPWM_DB_COUNTER_CLOCK_FULL_CYCLE);
    EPWM_setRisingEdgeDeadBandDelayInput(base, EPWM_DB_INPUT_EPWMA);
    EPWM_setFallingEdgeDeadBandDelayInput(base, EPWM_DB_INPUT_EPWMA);
    EPWM_setDeadBandDelayPolarity(base, EPWM_DB_RED, EPWM_DB_POLARITY_ACTIVE_HIGH);
    EPWM_setDeadBandDelayPolarity(base, EPWM_DB_FED, EPWM_DB_POLARITY_ACTIVE_LOW);
    EPWM_setRisingEdgeDelayCount(base, dead_time_counts);
    EPWM_setFallingEdgeDelayCount(base, dead_time_counts);
    EPWM_setDeadBandDelayMode(base, EPWM_DB_RED, true);
    EPWM_setDeadBandDelayMode(base, EPWM_DB_FED, true);

    /* Trip: 이 모터의 X-BAR TRIPn → DCAH. DCAH High = DCAEVT1 → OST. */
    EPWM_selectDigitalCompareTripInput(
        base,
        (EPWM_DigitalCompareTripInput)config->dc_trip_input,
        EPWM_DC_TYPE_DCAH
    );
    EPWM_setTripZoneDigitalCompareEventCondition(
        base,
        EPWM_TZ_DC_OUTPUT_A1,
        EPWM_TZ_EVENT_DCXH_HIGH
    );
    EPWM_setDigitalCompareEventSource(
        base,
        EPWM_DC_MODULE_A,
        EPWM_DC_EVENT_1,
        EPWM_DC_EVENT_SOURCE_ORIG_SIGNAL
    );
    EPWM_setDigitalCompareEventSyncMode(
        base,
        EPWM_DC_MODULE_A,
        EPWM_DC_EVENT_1,
        EPWM_DC_EVENT_INPUT_NOT_SYNCED
    );
    EPWM_enableTripZoneSignals(base, EPWM_TZ_SIGNAL_DCAEVT1 | EPWM_TZ_SIGNAL_CBC6);

    /* OST/CBC가 걸리면 A, B 모두 Low. DC event 자체의 별도 action은 쓰지 않는다. */
    EPWM_setTripZoneAction(base, EPWM_TZ_ACTION_EVENT_TZA, EPWM_TZ_ACTION_LOW);
    EPWM_setTripZoneAction(base, EPWM_TZ_ACTION_EVENT_TZB, EPWM_TZ_ACTION_LOW);
    EPWM_setTripZoneAction(base, EPWM_TZ_ACTION_EVENT_DCAEVT1, EPWM_TZ_ACTION_DISABLE);
    EPWM_setTripZoneAction(base, EPWM_TZ_ACTION_EVENT_DCAEVT2, EPWM_TZ_ACTION_DISABLE);
    EPWM_setTripZoneAction(base, EPWM_TZ_ACTION_EVENT_DCBEVT1, EPWM_TZ_ACTION_DISABLE);
    EPWM_setTripZoneAction(base, EPWM_TZ_ACTION_EVENT_DCBEVT2, EPWM_TZ_ACTION_DISABLE);

    /* 초기 상태: software OST로 출력 차단. */
    EPWM_forceTripZoneEvent(base, EPWM_TZ_FORCE_EVENT_OST);
}

static void pwm_driver_configure_comparator(
    const pwm_driver_t *self,
    const pwm_driver_comparator_config_t *comparator
)
{
    const uint32_t base = comparator->cmpss_base;

    ASysCtl_selectCMPHPMux(
        (ASysCtl_CMPHPMuxSelect)comparator->hp_mux_select,
        comparator->input_mux_value
    );
    ASysCtl_selectCMPLPMux(
        (ASysCtl_CMPLPMuxSelect)comparator->lp_mux_select,
        comparator->input_mux_value
    );

    /* High: 입력 > DACH → +방향 과전류. Low: 입력 < DACL → -방향 과전류 (출력 반전) [TI-EX]. */
    CMPSS_configHighComparator(base, CMPSS_INSRC_DAC);
    CMPSS_configLowComparator(base, CMPSS_INSRC_DAC | CMPSS_INV_INVERTED);
    CMPSS_configOutputsHigh(base, CMPSS_TRIP_FILTER | CMPSS_TRIPOUT_FILTER);
    CMPSS_configOutputsLow(base, CMPSS_TRIP_FILTER | CMPSS_TRIPOUT_FILTER);
    CMPSS_setHysteresis(base, PWM_DRIVER_CMPSS_HYSTERESIS);
    CMPSS_configDACHigh(base, CMPSS_DACVAL_SYSCLK | CMPSS_DACSRC_SHDW);
    CMPSS_configDACLow(base, CMPSS_DACVAL_SYSCLK | CMPSS_DACSRC_SHDW);
    CMPSS_setDACValueHigh(base, self->dac_high_counts);
    CMPSS_setDACValueLow(base, self->dac_low_counts);
    CMPSS_configFilterHigh(
        base,
        PWM_DRIVER_CMPSS_FILTER_PRESCALE,
        PWM_DRIVER_CMPSS_FILTER_WINDOW,
        PWM_DRIVER_CMPSS_FILTER_THRESHOLD
    );
    CMPSS_initFilterHigh(base);
    CMPSS_configFilterLow(
        base,
        PWM_DRIVER_CMPSS_FILTER_PRESCALE,
        PWM_DRIVER_CMPSS_FILTER_WINDOW,
        PWM_DRIVER_CMPSS_FILTER_THRESHOLD
    );
    CMPSS_initFilterLow(base);
    CMPSS_clearFilterLatchHigh(base);
    CMPSS_clearFilterLatchLow(base);
    CMPSS_enableModule(base);

    XBAR_setEPWMMuxConfig(
        (XBAR_TripNum)self->config.xbar_trip,
        (XBAR_EPWMMuxConfig)comparator->xbar_mux_config
    );
}

static void pwm_driver_connect_pins(const pwm_driver_phase_config_t *phase)
{
    GPIO_setPadConfig(phase->gpio_high, GPIO_PIN_TYPE_STD);
    GPIO_setPadConfig(phase->gpio_low, GPIO_PIN_TYPE_STD);
    GPIO_setPinConfig(phase->pin_config_high);
    GPIO_setPinConfig(phase->pin_config_low);
}

pwm_driver_status_t pwm_driver_init(
    pwm_driver_t *self,
    const pwm_driver_config_t *config
)
{
    float period_counts;
    float dead_time_counts;
    float dac_offset_counts;
    float dac_high;
    float dac_low;
    uint16_t index;

    if ((self == NULL) || (config == NULL)) {
        return PWM_DRIVER_STATUS_INVALID_ARGUMENT;
    }

    period_counts = pwm_driver_round(config->tbclk_hz / (2.0f * config->pwm_frequency_hz));
    dead_time_counts = pwm_driver_round(config->dead_time_s * config->tbclk_hz);
    if (!(config->pwm_frequency_hz > 0.0f) || !(config->tbclk_hz > 0.0f) ||
        (period_counts < 100.0f) || (period_counts > 65535.0f) ||
        (dead_time_counts < 1.0f) || (dead_time_counts > 1023.0f) ||
        !(config->carrier_phase_deg >= 0.0f) || !(config->carrier_phase_deg < 360.0f)) {
        return PWM_DRIVER_STATUS_INVALID_TIMER;
    }
    if (!(config->overcurrent_trip_a > 0.0f) ||
        !(config->current_gain_a_per_count > 0.0f)) {
        return PWM_DRIVER_STATUS_INVALID_ARGUMENT;
    }

    dac_offset_counts = config->overcurrent_trip_a / config->current_gain_a_per_count;
    dac_high = pwm_driver_round(config->current_zero_counts + dac_offset_counts);
    dac_low = pwm_driver_round(config->current_zero_counts - dac_offset_counts);
    if ((dac_high > PWM_DRIVER_DAC_MAX_COUNTS) || (dac_low < 0.0f)) {
        /* Trip 전류가 센서 범위를 넘으면 비교기가 영영 동작하지 않는다. 거부한다. */
        return PWM_DRIVER_STATUS_INVALID_ARGUMENT;
    }

    self->config = *config;
    self->epwm_base[0] = config->phase_a.epwm_base;
    self->epwm_base[1] = config->phase_b.epwm_base;
    self->epwm_base[2] = config->phase_c.epwm_base;
    self->period_counts = (uint16_t)period_counts;
    self->dac_high_counts = (uint16_t)dac_high;
    self->dac_low_counts = (uint16_t)dac_low;
    self->hardware_trip_count = 0UL;
    self->is_enabled = false;
    self->was_hardware_trip_active = false;

    /* 1) ePWM 세 개: time base, AQ, deadband, trip zone, 그리고 OST 강제. */
    for (index = 0U; index < PWM_DRIVER_PHASE_COUNT; ++index) {
        pwm_driver_configure_phase(
            self,
            self->epwm_base[index],
            config->is_sync_source && (index == 0U),
            (uint16_t)dead_time_counts
        );
    }

    /* 2) ADC SOCA: 상 a의 ePWM이 CTR = 0에서 매 주기 낸다. */
    EPWM_setADCTriggerSource(self->epwm_base[0], EPWM_SOC_A, EPWM_SOC_TBCTR_ZERO);
    EPWM_setADCTriggerEventPrescale(self->epwm_base[0], EPWM_SOC_A, 1U);
    EPWM_enableADCTrigger(self->epwm_base[0], EPWM_SOC_A);

    /* 3) CMPSS 두 개 → 이 모터 전용 X-BAR TRIP. */
    XBAR_disableEPWMMux((XBAR_TripNum)config->xbar_trip, 0xFFFFFFFFUL);
    for (index = 0U; index < PWM_DRIVER_COMPARATOR_COUNT; ++index) {
        pwm_driver_configure_comparator(self, &config->comparator[index]);
    }
    XBAR_enableEPWMMux(
        (XBAR_TripNum)config->xbar_trip,
        config->comparator[0].xbar_mux_mask | config->comparator[1].xbar_mux_mask
    );

    /* 4) 비교기 안정 후 설정 중 생긴 latch·flag를 지우고, OST는 다시 강제한다. */
    DEVICE_DELAY_US(10UL);
    pwm_driver_clear_comparator_latches(self);
    for (index = 0U; index < PWM_DRIVER_PHASE_COUNT; ++index) {
        EPWM_clearTripZoneFlag(
            self->epwm_base[index],
            EPWM_TZ_INTERRUPT | EPWM_TZ_FLAG_DCAEVT1 | EPWM_TZ_FLAG_CBC
        );
        EPWM_clearOneShotTripZoneFlag(self->epwm_base[index], EPWM_TZ_OST_FLAG_DCAEVT1);
    }
    pwm_driver_force_trip(self);

    /* 5) 마지막으로 핀을 ePWM에 연결한다. 출력은 OST로 Low다. */
    pwm_driver_connect_pins(&config->phase_a);
    pwm_driver_connect_pins(&config->phase_b);
    pwm_driver_connect_pins(&config->phase_c);

    self->is_initialized = true;
    return PWM_DRIVER_STATUS_OK;
}

pwm_driver_status_t pwm_driver_enable(pwm_driver_t *self)
{
    pwm_driver_status_t status = PWM_DRIVER_STATUS_OK;
    uint16_t interrupt_state;
    uint16_t index;

    if ((self == NULL) || !self->is_initialized) {
        return PWM_DRIVER_STATUS_INVALID_ARGUMENT;
    }

    /* main loop에서 부른다. 같은 모터의 ADC ISR이 flag 확인과 is_enabled 사이에 끼지 않게 막는다. */
    interrupt_state = __disable_interrupts();
    if (pwm_driver_is_hardware_trip_active_fast(self) ||
        pwm_driver_is_comparator_tripping(self)) {
        status = PWM_DRIVER_STATUS_HARDWARE_TRIP_ACTIVE;
    } else {
        /* OST flag를 지우면 출력이 AQ/deadband 상태로 돌아간다. CBC flag도 함께 지운다. */
        for (index = 0U; index < PWM_DRIVER_PHASE_COUNT; ++index) {
            EPWM_clearTripZoneFlag(
                self->epwm_base[index],
                EPWM_TZ_INTERRUPT | EPWM_TZ_FLAG_OST | EPWM_TZ_FLAG_CBC
            );
        }
        self->is_enabled = true;
    }
    __restore_interrupts(interrupt_state);
    return status;
}

pwm_driver_status_t pwm_driver_disable(pwm_driver_t *self)
{
    uint16_t interrupt_state;

    if ((self == NULL) || !self->is_initialized) {
        return PWM_DRIVER_STATUS_INVALID_ARGUMENT;
    }

    /* is_enabled를 먼저 내린다: ISR이 "켜진 상태인데 OST" 를 hardware trip으로 오인하지 않게. */
    interrupt_state = __disable_interrupts();
    self->is_enabled = false;
    pwm_driver_force_trip(self);
    __restore_interrupts(interrupt_state);
    return PWM_DRIVER_STATUS_OK;
}

void pwm_driver_set_duty_fast(
    const pwm_driver_t *self,
    const abc_t *duty
)
{
    const float period = (float)self->period_counts;
    float value_a = duty->a;
    float value_b = duty->b;
    float value_c = duty->c;

    value_a = (value_a > 1.0f) ? 1.0f : ((value_a > 0.0f) ? value_a : 0.0f);
    value_b = (value_b > 1.0f) ? 1.0f : ((value_b > 0.0f) ? value_b : 0.0f);
    value_c = (value_c > 1.0f) ? 1.0f : ((value_c > 0.0f) ? value_c : 0.0f);

    EPWM_setCounterCompareValue(
        self->epwm_base[0],
        EPWM_COUNTER_COMPARE_A,
        (uint16_t)(period * value_a)
    );
    EPWM_setCounterCompareValue(
        self->epwm_base[1],
        EPWM_COUNTER_COMPARE_A,
        (uint16_t)(period * value_b)
    );
    EPWM_setCounterCompareValue(
        self->epwm_base[2],
        EPWM_COUNTER_COMPARE_A,
        (uint16_t)(period * value_c)
    );
}

pwm_driver_status_t pwm_driver_set_duty(
    pwm_driver_t *self,
    const abc_t *duty
)
{
    if ((self == NULL) || (duty == NULL) || !self->is_initialized) {
        return PWM_DRIVER_STATUS_INVALID_ARGUMENT;
    }
    if (!(duty->a >= 0.0f) || !(duty->a <= 1.0f) ||
        !(duty->b >= 0.0f) || !(duty->b <= 1.0f) ||
        !(duty->c >= 0.0f) || !(duty->c <= 1.0f)) {
        return PWM_DRIVER_STATUS_INVALID_ARGUMENT;
    }

    pwm_driver_set_duty_fast(self, duty);
    return PWM_DRIVER_STATUS_OK;
}

bool pwm_driver_is_hardware_trip_active_fast(pwm_driver_t *self)
{
    bool is_active = false;
    uint16_t index;

    /* 주 판정: DCAEVT1 trip flag (CMPSS → X-BAR → DCAEVT1이 남긴 latch).
     * 보조 판정: software로 켠 상태인데 OST가 서 있음 = software 외의 원인이 출력을 껐다.
     * DCAEVT1 flag 동작이 기대와 달라도 trip을 놓치지 않게 한다 (확인 필요 — bring-up 시험). */
    for (index = 0U; index < PWM_DRIVER_PHASE_COUNT; ++index) {
        const uint16_t flags = EPWM_getTripZoneFlagStatus(self->epwm_base[index]);

        if (((flags & EPWM_TZ_FLAG_DCAEVT1) != 0U) ||
            (self->is_enabled && ((flags & EPWM_TZ_FLAG_OST) != 0U))) {
            is_active = true;
        }
    }

    if (is_active) {
        /* Hardware가 이미 출력을 껐다. Software OST도 걸어 두고 논리 상태를 맞춘다. */
        self->is_enabled = false;
        pwm_driver_force_trip(self);
        if (!self->was_hardware_trip_active) {
            ++self->hardware_trip_count;
        }
    }
    self->was_hardware_trip_active = is_active;
    return is_active;
}

pwm_driver_status_t pwm_driver_clear_hardware_trip(pwm_driver_t *self)
{
    uint16_t index;

    if ((self == NULL) || !self->is_initialized || self->is_enabled) {
        return PWM_DRIVER_STATUS_INVALID_ARGUMENT;
    }

    pwm_driver_clear_comparator_latches(self);
    if (pwm_driver_is_comparator_tripping(self)) {
        return PWM_DRIVER_STATUS_HARDWARE_TRIP_ACTIVE;
    }

    /* DCAEVT1 flag만 지운다. TZFLG.OST는 남겨 출력 차단을 유지한다 (enable에서 푼다). */
    for (index = 0U; index < PWM_DRIVER_PHASE_COUNT; ++index) {
        EPWM_clearTripZoneFlag(self->epwm_base[index], EPWM_TZ_FLAG_DCAEVT1);
        EPWM_clearOneShotTripZoneFlag(self->epwm_base[index], EPWM_TZ_OST_FLAG_DCAEVT1);
    }
    pwm_driver_force_trip(self);
    return PWM_DRIVER_STATUS_OK;
}
