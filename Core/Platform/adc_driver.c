/**
 * @file adc_driver.c
 * @brief C2000 ADC driver 구현.
 */

#include "adc_driver.h"

#include <stddef.h>

#include "device.h"
#include "driverlib.h"

#define ADC_DRIVER_INPUT_COUNT  (4U)
#define ADC_DRIVER_MAX_CODE     (4095U)

/**
 * TI 듀얼 예제가 analog mode로 두는 AGPIO 핀 [TI-EX `hal.c` HAL_setupADCs]. 우리 보드의 전류·VDC
 * 아날로그 핀 배치는 이 예제와 같다 (`docs/02` §2). 디지털로 쓰는 GPIO(0–63)와 겹치지 않는다.
 */
static const uint16_t adc_driver_analog_pins[] = {
    244U, 228U, 233U, 226U, 232U, 209U, 210U, 208U, 234U, 236U, 251U,
    238U, 242U, 237U, 239U, 212U, 215U, 213U, 211U, 214U, 245U, 252U, 235U,
};

static const uint32_t adc_driver_module_bases[] = {
    ADCA_BASE, ADCB_BASE, ADCC_BASE, ADCD_BASE,
};

static bool adc_driver_is_module_base(uint32_t base)
{
    uint16_t index;

    for (index = 0U; index < (sizeof(adc_driver_module_bases) /
                              sizeof(adc_driver_module_bases[0])); ++index) {
        if (adc_driver_module_bases[index] == base) {
            return true;
        }
    }
    return false;
}

void adc_driver_init_common(void)
{
    uint16_t index;

    for (index = 0U; index < (sizeof(adc_driver_analog_pins) /
                              sizeof(adc_driver_analog_pins[0])); ++index) {
        GPIO_setAnalogMode(adc_driver_analog_pins[index], GPIO_ANALOG_ENABLED);
    }

    /* 내부 reference, 0–3.3 V 범위 (`docs/03` §1). 이 함수는 모든 ADC 모듈에 함께 적용된다. */
    ADC_setVREF(ADCA_BASE, ADC_REFERENCE_INTERNAL, ADC_REFERENCE_3_3V);
    SysCtl_delay(1000UL);

    for (index = 0U; index < (sizeof(adc_driver_module_bases) /
                              sizeof(adc_driver_module_bases[0])); ++index) {
        const uint32_t base = adc_driver_module_bases[index];

        /* ADCCLK = 150 MHz / 2 = 75 MHz [TI-EX]. */
        ADC_setPrescaler(base, ADC_CLK_DIV_2_0);
        ADC_setInterruptPulseMode(base, ADC_PULSE_END_OF_CONV);
        ADC_disableBurstMode(base);
        ADC_setSOCPriority(base, ADC_PRI_ALL_HIPRI);
        ADC_enableConverter(base);
    }

    /* ADC 전원 안정 시간 (1 ms 이상) [TI-EX]. */
    DEVICE_DELAY_US(1000UL);
}

static void adc_driver_clear_flags(const adc_driver_t *self)
{
    const ADC_IntNumber int_number = (ADC_IntNumber)self->config.interrupt_number;
    uint16_t index;

    for (index = 0U; index < ADC_DRIVER_INPUT_COUNT; ++index) {
        ADC_clearInterruptStatus(self->adc_base[index], int_number);
    }
}

adc_driver_status_t adc_driver_init(
    adc_driver_t *self,
    const adc_driver_config_t *config
)
{
    const adc_driver_input_config_t *inputs[ADC_DRIVER_INPUT_COUNT];
    bool is_interrupt_base_used = false;
    uint16_t index;
    uint16_t other;

    if ((self == NULL) || (config == NULL)) {
        return ADC_DRIVER_STATUS_INVALID_ARGUMENT;
    }

    inputs[0] = &config->phase_a;
    inputs[1] = &config->phase_b;
    inputs[2] = &config->phase_c;
    inputs[3] = &config->dc_link;

    if ((config->sample_window_cycles < 1UL) ||
        (config->sample_window_cycles > 512UL) ||
        (config->soc_number > (uint16_t)ADC_SOC_NUMBER15) ||
        (config->interrupt_number > (uint16_t)ADC_INT_NUMBER4)) {
        return ADC_DRIVER_STATUS_INVALID_CONFIG;
    }
    for (index = 0U; index < ADC_DRIVER_INPUT_COUNT; ++index) {
        if (!adc_driver_is_module_base(inputs[index]->adc_base)) {
            return ADC_DRIVER_STATUS_INVALID_CONFIG;
        }
        for (other = index + 1U; other < ADC_DRIVER_INPUT_COUNT; ++other) {
            if (inputs[index]->adc_base == inputs[other]->adc_base) {
                return ADC_DRIVER_STATUS_INVALID_CONFIG;
            }
        }
        if (inputs[index]->adc_base == config->interrupt_adc_base) {
            is_interrupt_base_used = true;
        }
    }
    if (!is_interrupt_base_used) {
        return ADC_DRIVER_STATUS_INVALID_CONFIG;
    }

    self->config = *config;
    self->overrun_count = 0UL;
    self->not_ready_count = 0UL;
    self->is_running = false;
    self->has_sync_error = false;

    for (index = 0U; index < ADC_DRIVER_INPUT_COUNT; ++index) {
        const uint32_t base = inputs[index]->adc_base;
        const ADC_IntNumber int_number = (ADC_IntNumber)config->interrupt_number;

        self->adc_base[index] = base;
        ADC_setupSOC(
            base,
            (ADC_SOCNumber)config->soc_number,
            (ADC_Trigger)config->trigger,
            (ADC_Channel)inputs[index]->channel,
            config->sample_window_cycles
        );
        ADC_setInterruptSOCTrigger(
            base,
            (ADC_SOCNumber)config->soc_number,
            ADC_INT_SOC_TRIGGER_NONE
        );
        ADC_setInterruptSource(base, int_number, config->soc_number);
        ADC_disableContinuousMode(base, int_number);
        /* 네 모듈 모두 flag는 세우고, CPU 인터럽트는 start에서 interrupt_adc_base만 연다. */
        ADC_enableInterrupt(base, int_number);
        ADC_clearInterruptStatus(base, int_number);
        ADC_clearInterruptOverflowStatus(base, int_number);
    }

    self->is_initialized = true;
    return ADC_DRIVER_STATUS_OK;
}

adc_driver_status_t adc_driver_start(adc_driver_t *self)
{
    uint16_t index;

    if (self == NULL) {
        return ADC_DRIVER_STATUS_INVALID_ARGUMENT;
    }
    if (!self->is_initialized || self->is_running) {
        return ADC_DRIVER_STATUS_INVALID_STATE;
    }

    for (index = 0U; index < ADC_DRIVER_INPUT_COUNT; ++index) {
        ADC_clearInterruptOverflowStatus(
            self->adc_base[index],
            (ADC_IntNumber)self->config.interrupt_number
        );
    }
    adc_driver_clear_flags(self);
    self->is_running = true;
    return ADC_DRIVER_STATUS_OK;
}

adc_driver_status_t adc_driver_stop(adc_driver_t *self)
{
    if (self == NULL) {
        return ADC_DRIVER_STATUS_INVALID_ARGUMENT;
    }
    if (!self->is_initialized || !self->is_running) {
        return ADC_DRIVER_STATUS_INVALID_STATE;
    }

    self->is_running = false;
    return ADC_DRIVER_STATUS_OK;
}

adc_driver_status_t adc_driver_read_raw_fast(
    adc_driver_t *self,
    adc_driver_raw_sample_t *sample
)
{
    const ADC_IntNumber int_number = (ADC_IntNumber)self->config.interrupt_number;
    const ADC_SOCNumber soc_number = (ADC_SOCNumber)self->config.soc_number;
    bool has_overrun = false;
    uint16_t index;

    for (index = 0U; index < ADC_DRIVER_INPUT_COUNT; ++index) {
        if (!ADC_getInterruptStatus(self->adc_base[index], int_number)) {
            ++self->not_ready_count;
            return ADC_DRIVER_STATUS_NOT_READY;
        }
    }

    sample->phase_a = ADC_readResult(self->config.phase_a.result_base, soc_number);
    sample->phase_b = ADC_readResult(self->config.phase_b.result_base, soc_number);
    sample->phase_c = ADC_readResult(self->config.phase_c.result_base, soc_number);
    sample->dc_link = ADC_readResult(self->config.dc_link.result_base, soc_number);

    for (index = 0U; index < ADC_DRIVER_INPUT_COUNT; ++index) {
        if (ADC_getInterruptOverflowStatus(self->adc_base[index], int_number)) {
            ADC_clearInterruptOverflowStatus(self->adc_base[index], int_number);
            has_overrun = true;
        }
        ADC_clearInterruptStatus(self->adc_base[index], int_number);
    }

    if (has_overrun) {
        ++self->overrun_count;
        return ADC_DRIVER_STATUS_OVERRUN;
    }
    return ADC_DRIVER_STATUS_OK;
}

adc_driver_status_t adc_driver_read_raw(
    adc_driver_t *self,
    adc_driver_raw_sample_t *sample
)
{
    adc_driver_status_t status;

    if ((self == NULL) || (sample == NULL)) {
        return ADC_DRIVER_STATUS_INVALID_ARGUMENT;
    }
    if (!self->is_initialized || !self->is_running) {
        return ADC_DRIVER_STATUS_INVALID_STATE;
    }

    status = adc_driver_read_raw_fast(self, sample);
    if ((status == ADC_DRIVER_STATUS_OK) &&
        ((sample->phase_a > ADC_DRIVER_MAX_CODE) ||
         (sample->phase_b > ADC_DRIVER_MAX_CODE) ||
         (sample->phase_c > ADC_DRIVER_MAX_CODE) ||
         (sample->dc_link > ADC_DRIVER_MAX_CODE))) {
        return ADC_DRIVER_STATUS_INVALID_SAMPLE;
    }
    return status;
}

void adc_driver_clear_interrupt_fast(adc_driver_t *self)
{
    adc_driver_clear_flags(self);
}
