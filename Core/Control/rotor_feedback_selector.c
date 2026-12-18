/**
 * @file rotor_feedback_selector.c
 * @brief Hall/sensorless FOC angle source selector 구현.
 * @ingroup control_rotor_feedback_selector
 */

#include "rotor_feedback_selector.h"

#include <float.h>
#include <math.h>
#include <stddef.h>

#define ROTOR_FEEDBACK_SELECTOR_HALF_PI_F (1.57079632679489661923f)

static bool rotor_feedback_selector_float_is_finite(float value)
{
    return (value <= FLT_MAX) && (value >= -FLT_MAX);
}

static bool rotor_feedback_selector_config_is_valid(
    const rotor_feedback_selector_config_t *config
)
{
    return rotor_feedback_selector_float_is_finite(config->enter_angle_error_rad) &&
        rotor_feedback_selector_float_is_finite(config->exit_angle_error_rad) &&
        rotor_feedback_selector_float_is_finite(config->enter_speed_error_ratio) &&
        rotor_feedback_selector_float_is_finite(config->exit_speed_error_ratio) &&
        rotor_feedback_selector_float_is_finite(config->enter_dwell_s) &&
        rotor_feedback_selector_float_is_finite(config->exit_dwell_s) &&
        rotor_feedback_selector_float_is_finite(config->update_period_s) &&
        (config->enter_angle_error_rad > 0.0f) &&
        (config->exit_angle_error_rad >= config->enter_angle_error_rad) &&
        (config->exit_angle_error_rad < ROTOR_FEEDBACK_SELECTOR_HALF_PI_F) &&
        (config->enter_speed_error_ratio > 0.0f) &&
        (config->exit_speed_error_ratio >= config->enter_speed_error_ratio) &&
        (config->enter_dwell_s >= 0.0f) &&
        (config->exit_dwell_s >= 0.0f) &&
        (config->update_period_s > 0.0f);
}

/* Dwell 시간을 update 횟수로 올림 환산한다. 0 s도 최소 1회 성립을 요구한다. */
static uint32_t rotor_feedback_selector_dwell_samples(
    float dwell_s,
    float update_period_s
)
{
    const float samples = ceilf(dwell_s / update_period_s);

    if (samples < 1.0f) {
        return 1U;
    }
    if (samples >= 4294967295.0f) {
        return UINT32_MAX;
    }
    return (uint32_t)samples;
}

/* |omega_sl - omega_hall| <= ratio * |omega_hall|. 같은 부호와 0이 아닌 Hall 속도를 요구한다. */
static bool rotor_feedback_selector_is_speed_within(
    float hall_omega_e_rad_s,
    float sensorless_omega_e_rad_s,
    float ratio
)
{
    const float hall_magnitude = fabsf(hall_omega_e_rad_s);

    if ((hall_magnitude <= 0.0f) ||
        ((hall_omega_e_rad_s * sensorless_omega_e_rad_s) <= 0.0f)) {
        return false;
    }
    return fabsf(sensorless_omega_e_rad_s - hall_omega_e_rad_s) <=
        (ratio * hall_magnitude);
}

rotor_feedback_selector_status_t rotor_feedback_selector_init(
    rotor_feedback_selector_t *self,
    const rotor_feedback_selector_config_t *config
)
{
    if ((self == NULL) || (config == NULL)) {
        return ROTOR_FEEDBACK_SELECTOR_STATUS_INVALID_ARGUMENT;
    }
    if (!rotor_feedback_selector_config_is_valid(config)) {
        return ROTOR_FEEDBACK_SELECTOR_STATUS_INVALID_CONFIG;
    }

    self->config = *config;
    self->enter_angle_error_cos = cosf(config->enter_angle_error_rad);
    self->exit_angle_error_cos = cosf(config->exit_angle_error_rad);
    self->enter_dwell_samples = rotor_feedback_selector_dwell_samples(
        config->enter_dwell_s,
        config->update_period_s
    );
    self->exit_dwell_samples = rotor_feedback_selector_dwell_samples(
        config->exit_dwell_s,
        config->update_period_s
    );
    self->transition_count = 0U;
    self->fallback_count = 0U;
    self->source = ROTOR_FEEDBACK_SOURCE_HALL;
    self->is_initialized = true;
    return ROTOR_FEEDBACK_SELECTOR_STATUS_OK;
}

rotor_feedback_selector_status_t rotor_feedback_selector_reset(
    rotor_feedback_selector_t *self
)
{
    if (self == NULL) {
        return ROTOR_FEEDBACK_SELECTOR_STATUS_INVALID_ARGUMENT;
    }
    if (!self->is_initialized) {
        return ROTOR_FEEDBACK_SELECTOR_STATUS_INVALID_STATE;
    }

    self->transition_count = 0U;
    self->source = ROTOR_FEEDBACK_SOURCE_HALL;
    return ROTOR_FEEDBACK_SELECTOR_STATUS_OK;
}

rotor_feedback_source_t rotor_feedback_selector_update(
    rotor_feedback_selector_t *self,
    const rotor_feedback_selector_input_t *input
)
{
    if ((self == NULL) || (input == NULL) || !self->is_initialized) {
        return ROTOR_FEEDBACK_SOURCE_HALL;
    }

    const bool is_prerequisite_met = input->is_sensorless_enabled &&
        input->is_sensorless_locked &&
        input->has_valid_hall_speed;

    if (self->source == ROTOR_FEEDBACK_SOURCE_SENSORLESS) {
        if (!is_prerequisite_met || input->is_angle_rejected_fast) {
            /* 전제 조건이 깨지면 dwell 없이 즉시 Hall로 복귀한다. */
            self->source = ROTOR_FEEDBACK_SOURCE_HALL;
            self->transition_count = 0U;
            ++self->fallback_count;
            return self->source;
        }

        const bool is_error_exceeded =
            (input->angle_error_cos < self->exit_angle_error_cos) ||
            !rotor_feedback_selector_is_speed_within(
                input->hall_omega_e_rad_s,
                input->sensorless_omega_e_rad_s,
                self->config.exit_speed_error_ratio
            );

        if (is_error_exceeded) {
            ++self->transition_count;
            if (self->transition_count >= self->exit_dwell_samples) {
                self->source = ROTOR_FEEDBACK_SOURCE_HALL;
                self->transition_count = 0U;
                ++self->fallback_count;
            }
        } else {
            self->transition_count = 0U;
        }
        return self->source;
    }

    const bool is_enter_condition = is_prerequisite_met &&
        !input->is_angle_rejected_fast &&
        (input->angle_error_cos >= self->enter_angle_error_cos) &&
        rotor_feedback_selector_is_speed_within(
            input->hall_omega_e_rad_s,
            input->sensorless_omega_e_rad_s,
            self->config.enter_speed_error_ratio
        );

    if (is_enter_condition) {
        ++self->transition_count;
        if (self->transition_count >= self->enter_dwell_samples) {
            self->source = ROTOR_FEEDBACK_SOURCE_SENSORLESS;
            self->transition_count = 0U;
        }
    } else {
        self->transition_count = 0U;
    }
    return self->source;
}
