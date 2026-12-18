/**
 * @file pll.c
 * @brief Extended-EMF vector로 전기각/각속도를 추종하는 discrete PLL 구현.
 * @ingroup control_pll
 */

#include "pll.h"

#include <float.h>
#include <math.h>
#include <stddef.h>

#define PLL_TWO_PI_F (6.28318530717958647692f)

static bool pll_float_is_finite(float value)
{
    return (value <= FLT_MAX) && (value >= -FLT_MAX);
}

static bool pll_lock_config_is_valid(const pll_lock_config_t *lock)
{
    return pll_float_is_finite(lock->enter_emf_magnitude_v) &&
        pll_float_is_finite(lock->exit_emf_magnitude_v) &&
        pll_float_is_finite(lock->enter_phase_error) &&
        pll_float_is_finite(lock->exit_phase_error) &&
        pll_float_is_finite(lock->phase_error_filter_time_constant_s) &&
        pll_float_is_finite(lock->enter_dwell_s) &&
        pll_float_is_finite(lock->exit_dwell_s) &&
        pll_float_is_finite(lock->update_period_s) &&
        (lock->exit_emf_magnitude_v >= 0.0f) &&
        (lock->enter_emf_magnitude_v >= lock->exit_emf_magnitude_v) &&
        (lock->enter_phase_error > 0.0f) &&
        (lock->exit_phase_error >= lock->enter_phase_error) &&
        (lock->exit_phase_error <= 1.0f) &&
        (lock->phase_error_filter_time_constant_s > 0.0f) &&
        (lock->enter_dwell_s >= 0.0f) &&
        (lock->exit_dwell_s >= 0.0f) &&
        (lock->update_period_s > 0.0f);
}

static bool pll_config_is_valid(const pll_config_t *config)
{
    return pll_float_is_finite(config->min_emf_magnitude_v) &&
        pll_float_is_finite(config->sampling_period_s) &&
        (config->min_emf_magnitude_v >= 0.0f) &&
        (config->sampling_period_s > 0.0f);
}

/* Dwell 시간을 update 횟수로 올림 환산한다. 0 s도 최소 1회 성립을 요구한다. */
static uint32_t pll_dwell_samples(float dwell_s, float sampling_period_s)
{
    const float samples = ceilf(dwell_s / sampling_period_s);

    if (samples < 1.0f) {
        return 1U;
    }
    if (samples >= 4294967295.0f) {
        return UINT32_MAX;
    }
    return (uint32_t)samples;
}

static void pll_lock_detector_clear(pll_lock_detector_t *self)
{
    self->phase_error_abs_filtered = 1.0f;
    self->is_locked = false;
    self->transition_count = 0U;
}

static void pll_clear_runtime(pll_t *self)
{
    self->output.cos_theta_hat = 1.0f;
    self->output.sin_theta_hat = 0.0f;
    self->output.omega_e_rad_s = 0.0f;
    self->output.phase_error = 0.0f;
    self->output.emf_magnitude_sq_v2 = 0.0f;
    self->output.has_valid_speed = false;
}

pll_status_t pll_init(pll_t *self, const pll_config_t *config)
{
    if ((self == NULL) || (config == NULL)) {
        return PLL_STATUS_INVALID_ARGUMENT;
    }
    if (!pll_config_is_valid(config)) {
        return PLL_STATUS_INVALID_CONFIG;
    }

    pll_t initialized = {0};
    initialized.config = *config;
    if (pi_controller_init(&initialized.speed_pi, &config->speed_pi) !=
        PI_CONTROLLER_STATUS_OK) {
        return PLL_STATUS_INVALID_CONFIG;
    }
    initialized.min_emf_magnitude_sq_v2 =
        config->min_emf_magnitude_v * config->min_emf_magnitude_v;
    pll_clear_runtime(&initialized);
    initialized.is_initialized = true;

    *self = initialized;
    return PLL_STATUS_OK;
}

pll_status_t pll_reset(pll_t *self)
{
    if (self == NULL) {
        return PLL_STATUS_INVALID_ARGUMENT;
    }
    if (!self->is_initialized) {
        return PLL_STATUS_INVALID_STATE;
    }
    if (pi_controller_reset(&self->speed_pi) != PI_CONTROLLER_STATUS_OK) {
        return PLL_STATUS_INVALID_STATE;
    }

    pll_clear_runtime(self);
    return PLL_STATUS_OK;
}

pll_status_t pll_seed_from_rotator(
    pll_t *self,
    float cos_theta,
    float sin_theta,
    float omega_e_rad_s
)
{
    if (self == NULL) {
        return PLL_STATUS_INVALID_ARGUMENT;
    }
    if (!self->is_initialized) {
        return PLL_STATUS_INVALID_STATE;
    }
    if (!pll_float_is_finite(cos_theta) || !pll_float_is_finite(sin_theta) ||
        !pll_float_is_finite(omega_e_rad_s)) {
        return PLL_STATUS_INVALID_ARGUMENT;
    }
    if (pi_controller_seed(&self->speed_pi, omega_e_rad_s) !=
        PI_CONTROLLER_STATUS_OK) {
        return PLL_STATUS_INVALID_ARGUMENT;
    }

    self->output.cos_theta_hat = cos_theta;
    self->output.sin_theta_hat = sin_theta;
    self->output.omega_e_rad_s = omega_e_rad_s;
    self->output.phase_error = 0.0f;
    self->output.emf_magnitude_sq_v2 = 0.0f;
    self->output.has_valid_speed = false;

    return PLL_STATUS_OK;
}

pll_status_t pll_seed(
    pll_t *self,
    float theta_e_rad,
    float omega_e_rad_s
)
{
    if (!pll_float_is_finite(theta_e_rad)) {
        return PLL_STATUS_INVALID_ARGUMENT;
    }

    return pll_seed_from_rotator(
        self,
        cosf(theta_e_rad),
        sinf(theta_e_rad),
        omega_e_rad_s
    );
}

pll_status_t pll_update(
    pll_t *self,
    const alpha_beta_t *e_alpha_beta_hat,
    pll_output_t *output
)
{
    if ((self == NULL) || (e_alpha_beta_hat == NULL) || (output == NULL)) {
        return PLL_STATUS_INVALID_ARGUMENT;
    }
    if (!self->is_initialized) {
        return PLL_STATUS_INVALID_STATE;
    }
    if (!pll_float_is_finite(e_alpha_beta_hat->alpha) ||
        !pll_float_is_finite(e_alpha_beta_hat->beta)) {
        return PLL_STATUS_INVALID_ARGUMENT;
    }

    const pll_output_t *result = pll_update_fast(self, e_alpha_beta_hat);
    if (!pll_float_is_finite(result->cos_theta_hat) ||
        !pll_float_is_finite(result->sin_theta_hat) ||
        !pll_float_is_finite(result->omega_e_rad_s) ||
        !pll_float_is_finite(result->phase_error) ||
        !pll_float_is_finite(result->emf_magnitude_sq_v2)) {
        return PLL_STATUS_NUMERIC_ERROR;
    }

    *output = *result;
    return PLL_STATUS_OK;
}

pll_status_t pll_resolve_polarity(
    pll_t *self,
    float reference_cos_theta,
    float reference_sin_theta
)
{
    float dot_product;

    if (self == NULL) {
        return PLL_STATUS_INVALID_ARGUMENT;
    }
    if (!self->is_initialized) {
        return PLL_STATUS_INVALID_STATE;
    }
    if (!pll_float_is_finite(reference_cos_theta) ||
        !pll_float_is_finite(reference_sin_theta)) {
        return PLL_STATUS_INVALID_ARGUMENT;
    }

    dot_product =
        (reference_cos_theta * self->output.cos_theta_hat) +
        (reference_sin_theta * self->output.sin_theta_hat);
    if (dot_product < 0.0f) {
        self->output.cos_theta_hat = -self->output.cos_theta_hat;
        self->output.sin_theta_hat = -self->output.sin_theta_hat;
    }

    return PLL_STATUS_OK;
}

float pll_get_theta_e_rad(const pll_t *self)
{
    float theta_e_rad = atan2f(
        self->output.sin_theta_hat,
        self->output.cos_theta_hat
    );

    if (theta_e_rad < 0.0f) {
        theta_e_rad += PLL_TWO_PI_F;
    }

    return theta_e_rad;
}

pll_status_t pll_lock_detector_init(
    pll_lock_detector_t *self,
    const pll_lock_config_t *config
)
{
    if ((self == NULL) || (config == NULL)) {
        return PLL_STATUS_INVALID_ARGUMENT;
    }
    if (!pll_lock_config_is_valid(config)) {
        return PLL_STATUS_INVALID_CONFIG;
    }

    pll_lock_detector_t initialized = {0};
    initialized.config = *config;
    initialized.enter_emf_magnitude_sq_v2 =
        config->enter_emf_magnitude_v * config->enter_emf_magnitude_v;
    initialized.exit_emf_magnitude_sq_v2 =
        config->exit_emf_magnitude_v * config->exit_emf_magnitude_v;
    initialized.phase_error_filter_gain = config->update_period_s /
        (config->phase_error_filter_time_constant_s + config->update_period_s);
    initialized.enter_dwell_samples = pll_dwell_samples(
        config->enter_dwell_s,
        config->update_period_s
    );
    initialized.exit_dwell_samples = pll_dwell_samples(
        config->exit_dwell_s,
        config->update_period_s
    );
    pll_lock_detector_clear(&initialized);
    initialized.has_pll_update_reference = false;
    initialized.is_initialized = true;

    *self = initialized;
    return PLL_STATUS_OK;
}

pll_status_t pll_lock_detector_reset(pll_lock_detector_t *self)
{
    if (self == NULL) {
        return PLL_STATUS_INVALID_ARGUMENT;
    }
    if (!self->is_initialized) {
        return PLL_STATUS_INVALID_STATE;
    }

    pll_lock_detector_clear(self);
    self->has_pll_update_reference = false;
    return PLL_STATUS_OK;
}

bool pll_lock_detector_update(pll_lock_detector_t *self, const pll_t *pll)
{
    if ((self == NULL) || (pll == NULL) || !self->is_initialized ||
        !pll->is_initialized) {
        return false;
    }

    /* PLL output field는 ADC ISR이 갱신한다. 각 field를 한 번씩만 읽는다. */
    const uint32_t pll_update_count = pll->update_count;
    const float phase_error = pll->output.phase_error;
    const float emf_magnitude_sq_v2 = pll->output.emf_magnitude_sq_v2;
    const bool has_valid_speed = pll->output.has_valid_speed;
    const bool is_pll_stalled = self->has_pll_update_reference &&
        (pll_update_count == self->last_pll_update_count);

    self->last_pll_update_count = pll_update_count;
    self->has_pll_update_reference = true;

    if (is_pll_stalled) {
        pll_lock_detector_clear(self);
        return false;
    }

    if (has_valid_speed) {
        self->phase_error_abs_filtered += self->phase_error_filter_gain *
            (fabsf(phase_error) - self->phase_error_abs_filtered);
    } else {
        self->phase_error_abs_filtered = 1.0f;
    }

    /* 현재 상태를 바꾸는 쪽의 조건만 평가하고, dwell 동안 연속 성립해야 상태를 전환한다. */
    bool is_transition_condition;
    if (self->is_locked) {
        is_transition_condition =
            (emf_magnitude_sq_v2 < self->exit_emf_magnitude_sq_v2) ||
            (self->phase_error_abs_filtered > self->config.exit_phase_error);
    } else {
        is_transition_condition =
            (emf_magnitude_sq_v2 >= self->enter_emf_magnitude_sq_v2) &&
            (self->phase_error_abs_filtered <= self->config.enter_phase_error);
    }

    if (is_transition_condition) {
        ++self->transition_count;
        if (self->transition_count >= (self->is_locked ?
                self->exit_dwell_samples : self->enter_dwell_samples)) {
            self->is_locked = !self->is_locked;
            self->transition_count = 0U;
        }
    } else {
        self->transition_count = 0U;
    }

    return self->is_locked;
}

pll_status_t pll_reseed_monitor_init(
    pll_reseed_monitor_t *self,
    const pll_reseed_config_t *config
)
{
    if ((self == NULL) || (config == NULL)) {
        return PLL_STATUS_INVALID_ARGUMENT;
    }
    if (!pll_float_is_finite(config->min_reference_omega_e_rad_s) ||
        !pll_float_is_finite(config->max_speed_error_ratio) ||
        !pll_float_is_finite(config->dwell_s) ||
        !pll_float_is_finite(config->update_period_s) ||
        (config->min_reference_omega_e_rad_s < 0.0f) ||
        (config->max_speed_error_ratio <= 0.0f) ||
        (config->dwell_s < 0.0f) ||
        (config->update_period_s <= 0.0f)) {
        return PLL_STATUS_INVALID_CONFIG;
    }

    self->config = *config;
    self->dwell_samples = pll_dwell_samples(config->dwell_s, config->update_period_s);
    self->mismatch_count = 0U;
    self->request_count = 0U;
    self->is_initialized = true;
    return PLL_STATUS_OK;
}

void pll_reseed_monitor_reset(pll_reseed_monitor_t *self)
{
    if (self != NULL) {
        self->mismatch_count = 0U;
    }
}

bool pll_reseed_monitor_update(
    pll_reseed_monitor_t *self,
    float reference_omega_e_rad_s,
    bool has_valid_reference,
    float pll_omega_e_rad_s
)
{
    if ((self == NULL) || !self->is_initialized) {
        return false;
    }

    const float reference_magnitude = fabsf(reference_omega_e_rad_s);
    if (!has_valid_reference ||
        (reference_magnitude < self->config.min_reference_omega_e_rad_s) ||
        (reference_magnitude <= 0.0f)) {
        self->mismatch_count = 0U;
        return false;
    }

    const bool is_mismatch =
        ((reference_omega_e_rad_s * pll_omega_e_rad_s) <= 0.0f) ||
        (fabsf(pll_omega_e_rad_s - reference_omega_e_rad_s) >
            (self->config.max_speed_error_ratio * reference_magnitude));

    if (!is_mismatch) {
        self->mismatch_count = 0U;
        return false;
    }

    ++self->mismatch_count;
    if (self->mismatch_count < self->dwell_samples) {
        return false;
    }

    self->mismatch_count = 0U;
    ++self->request_count;
    return true;
}
