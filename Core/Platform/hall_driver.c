/**
 * @file hall_driver.c
 * @brief ADC ISR GPIO sampling 방식 Hall driver 구현.
 */

#include "hall_driver.h"

#include <stddef.h>

#include "driverlib.h"

/** GPIO qualification sampling 간격 [SYSCLK cycle]. 6 sample 창 = 5 x 2 x 30 / 150 MHz = 2 µs [C]. */
#define HALL_DRIVER_QUALIFICATION_DIVIDER  (60UL)

static uint8_t hall_driver_read_state(const hall_driver_t *self)
{
    uint8_t state = 0U;

    if (GPIO_readPin(self->config.gpio_hall_a) != 0UL) {
        state |= 0x4U;
    }
    if (GPIO_readPin(self->config.gpio_hall_b) != 0UL) {
        state |= 0x2U;
    }
    if (GPIO_readPin(self->config.gpio_hall_c) != 0UL) {
        state |= 0x1U;
    }
    return state;
}

static void hall_driver_load_active_feedback(
    const hall_driver_t *self,
    hall_driver_feedback_t *feedback
)
{
    const volatile hall_driver_feedback_t *source =
        &self->feedback_buffer[self->active_feedback_index];

    feedback->hall_state = source->hall_state;
    feedback->capture_ticks = source->capture_ticks;
    feedback->edge_rate_hz = source->edge_rate_hz;
    feedback->capture_count = source->capture_count;
    feedback->invalid_capture_count = source->invalid_capture_count;
    feedback->timeout_count = source->timeout_count;
    feedback->has_state_sample = source->has_state_sample;
    feedback->has_valid_edge_rate = source->has_valid_edge_rate;
    feedback->is_timed_out = source->is_timed_out;
}

static void hall_driver_publish_feedback(
    hall_driver_t *self,
    const hall_driver_feedback_t *feedback
)
{
    const uint32_t inactive_index = self->active_feedback_index ^ 1UL;
    volatile hall_driver_feedback_t *target = &self->feedback_buffer[inactive_index];

    target->hall_state = feedback->hall_state;
    target->capture_ticks = feedback->capture_ticks;
    target->edge_rate_hz = feedback->edge_rate_hz;
    target->capture_count = feedback->capture_count;
    target->invalid_capture_count = feedback->invalid_capture_count;
    target->timeout_count = feedback->timeout_count;
    target->has_state_sample = feedback->has_state_sample;
    target->has_valid_edge_rate = feedback->has_valid_edge_rate;
    target->is_timed_out = feedback->is_timed_out;
    __DMB();
    self->active_feedback_index = inactive_index;
}

static void hall_driver_configure_input(uint32_t gpio, uint32_t pin_config)
{
    GPIO_setPinConfig(pin_config);
    GPIO_setDirectionMode(gpio, GPIO_DIR_MODE_IN);
    GPIO_setPadConfig(gpio, GPIO_PIN_TYPE_STD);
    GPIO_setQualificationMode(gpio, GPIO_QUAL_6SAMPLE);
    GPIO_setQualificationPeriod(gpio, HALL_DRIVER_QUALIFICATION_DIVIDER);
}

hall_driver_status_t hall_driver_init(
    hall_driver_t *self,
    const hall_driver_config_t *config
)
{
    float timeout_samples;

    if ((self == NULL) || (config == NULL)) {
        return HALL_DRIVER_STATUS_INVALID_ARGUMENT;
    }
    if (!(config->sample_frequency_hz > 0.0f) || !(config->timeout_s > 0.0f)) {
        return HALL_DRIVER_STATUS_INVALID_CONFIG;
    }
    timeout_samples = config->sample_frequency_hz * config->timeout_s;
    if ((timeout_samples < 2.0f) || (timeout_samples > 1.0e9f)) {
        return HALL_DRIVER_STATUS_INVALID_CONFIG;
    }

    self->is_running = false;
    self->is_initialized = false;
    self->config = *config;
    self->timeout_samples = (uint32_t)timeout_samples;
    self->samples_since_edge = self->timeout_samples;
    self->active_feedback_index = 0UL;
    self->same_state_capture_count = 0UL;
    self->overcapture_count = 0UL;
    self->has_valid_interval_reference = false;
    self->capture_with_pending_timeout = false;

    {
        const hall_driver_feedback_t empty_feedback = {
            .hall_state = 0U,
            .capture_ticks = 0UL,
            .edge_rate_hz = 0.0f,
            .capture_count = 0UL,
            .invalid_capture_count = 0UL,
            .timeout_count = 0UL,
            .has_state_sample = false,
            .has_valid_edge_rate = false,
            .is_timed_out = true,
        };

        hall_driver_publish_feedback(self, &empty_feedback);
        hall_driver_publish_feedback(self, &empty_feedback);
    }

    hall_driver_configure_input(config->gpio_hall_a, config->pin_config_hall_a);
    hall_driver_configure_input(config->gpio_hall_b, config->pin_config_hall_b);
    hall_driver_configure_input(config->gpio_hall_c, config->pin_config_hall_c);

    self->is_initialized = true;
    return HALL_DRIVER_STATUS_OK;
}

hall_driver_status_t hall_driver_start(hall_driver_t *self)
{
    hall_driver_feedback_t feedback;

    if (self == NULL) {
        return HALL_DRIVER_STATUS_INVALID_ARGUMENT;
    }
    if (!self->is_initialized || self->is_running) {
        return HALL_DRIVER_STATUS_INVALID_STATE;
    }

    hall_driver_load_active_feedback(self, &feedback);
    feedback.hall_state = hall_driver_read_state(self);
    feedback.has_state_sample = true;
    feedback.has_valid_edge_rate = false;
    feedback.edge_rate_hz = 0.0f;
    feedback.is_timed_out = true;
    self->samples_since_edge = self->timeout_samples;
    self->has_valid_interval_reference = false;
    hall_driver_publish_feedback(self, &feedback);

    __DMB();
    self->is_running = true;
    return HALL_DRIVER_STATUS_OK;
}

hall_driver_status_t hall_driver_stop(hall_driver_t *self)
{
    if (self == NULL) {
        return HALL_DRIVER_STATUS_INVALID_ARGUMENT;
    }
    if (!self->is_initialized || !self->is_running) {
        return HALL_DRIVER_STATUS_INVALID_STATE;
    }

    self->is_running = false;
    return HALL_DRIVER_STATUS_OK;
}

void hall_driver_sample_fast(hall_driver_t *self)
{
    const volatile hall_driver_feedback_t *active;
    hall_driver_feedback_t feedback;
    uint8_t hall_state;

    if (!self->is_running) {
        return;
    }

    hall_state = hall_driver_read_state(self);
    active = &self->feedback_buffer[self->active_feedback_index];

    if (self->samples_since_edge < self->timeout_samples) {
        ++self->samples_since_edge;
    }

    if (hall_state != active->hall_state) {
        /* 새 edge. 이전 edge가 timeout 전에 있었으면 그 간격으로 edge 속도를 만든다.
         * 간격은 "edge가 보인 sample" 사이의 sample 수라 ±1 sample 양자화 오차가 있다. */
        hall_driver_load_active_feedback(self, &feedback);
        feedback.hall_state = hall_state;
        feedback.has_state_sample = true;
        feedback.capture_ticks = self->samples_since_edge;
        feedback.is_timed_out = false;
        if (self->has_valid_interval_reference &&
            (self->samples_since_edge < self->timeout_samples)) {
            feedback.edge_rate_hz = self->config.sample_frequency_hz /
                (float)self->samples_since_edge;
            feedback.has_valid_edge_rate = true;
        } else {
            feedback.edge_rate_hz = 0.0f;
            feedback.has_valid_edge_rate = false;
        }
        ++feedback.capture_count;
        self->has_valid_interval_reference = true;
        self->samples_since_edge = 0UL;
        hall_driver_publish_feedback(self, &feedback);
        return;
    }

    if ((self->samples_since_edge >= self->timeout_samples) && !active->is_timed_out) {
        hall_driver_load_active_feedback(self, &feedback);
        ++feedback.timeout_count;
        feedback.edge_rate_hz = 0.0f;
        feedback.has_valid_edge_rate = false;
        feedback.is_timed_out = true;
        self->has_valid_interval_reference = false;
        hall_driver_publish_feedback(self, &feedback);
    }
}

hall_driver_status_t hall_driver_get_feedback(
    const hall_driver_t *self,
    hall_driver_feedback_t *feedback
)
{
    if ((self == NULL) || (feedback == NULL)) {
        return HALL_DRIVER_STATUS_INVALID_ARGUMENT;
    }
    if (!self->is_initialized) {
        return HALL_DRIVER_STATUS_INVALID_STATE;
    }

    hall_driver_load_active_feedback(self, feedback);
    return HALL_DRIVER_STATUS_OK;
}

void hall_driver_get_signal_feedback_fast(
    const hall_driver_t *self,
    hall_driver_signal_feedback_t *feedback
)
{
    const uint32_t active_index = self->active_feedback_index;
    const volatile hall_driver_feedback_t *source;

    __DMB();
    source = &self->feedback_buffer[active_index];
    feedback->hall_state = source->hall_state;
    feedback->capture_count = source->capture_count;
    feedback->invalid_capture_count = source->invalid_capture_count;
    feedback->edge_rate_hz = source->edge_rate_hz;
    feedback->has_state_sample = source->has_state_sample;
    feedback->has_valid_edge_rate = source->has_valid_edge_rate;
    feedback->is_timed_out = source->is_timed_out;
}

hall_driver_status_t hall_driver_get_signal_feedback(
    const hall_driver_t *self,
    hall_driver_signal_feedback_t *feedback
)
{
    if ((self == NULL) || (feedback == NULL)) {
        return HALL_DRIVER_STATUS_INVALID_ARGUMENT;
    }
    if (!self->is_initialized) {
        return HALL_DRIVER_STATUS_INVALID_STATE;
    }

    hall_driver_get_signal_feedback_fast(self, feedback);
    return HALL_DRIVER_STATUS_OK;
}
