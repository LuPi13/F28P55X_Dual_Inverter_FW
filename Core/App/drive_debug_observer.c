/**
 * @file drive_debug_observer.c
 * @brief debugger Live Expression과 SWV용 1 kHz motor-drive 관측 snapshot을 구현한다.
 */

#include "drive_debug_observer.h"

#include <stddef.h>
#include <string.h>

bool drive_debug_observer_init(
    drive_debug_observer_t *self,
    uint32_t fast_loop_frequency_hz,
    uint32_t publish_frequency_hz
)
{
    if ((self == NULL) || (fast_loop_frequency_hz == 0U) || (publish_frequency_hz == 0U) ||
        ((fast_loop_frequency_hz % publish_frequency_hz) != 0U)) {
        return false;
    }

    memset((void *)&self->snapshot, 0, sizeof(self->snapshot));
    self->snapshot_sequence = 0U;
    self->fast_loop_interval =
        fast_loop_frequency_hz / publish_frequency_hz;
    self->fast_loop_divider = 0U;
    self->enabled = true;
    self->is_initialized = true;

    return true;
}

bool drive_debug_observer_is_capture_due_fast(drive_debug_observer_t *self)
{
    uint32_t next_divider;

    if ((self == NULL) || !self->is_initialized || !self->enabled) {
        return false;
    }

    next_divider = self->fast_loop_divider + 1U;
    if (next_divider < self->fast_loop_interval) {
        self->fast_loop_divider = next_divider;
        return false;
    }

    self->fast_loop_divider = 0U;
    return true;
}

void drive_debug_observer_publish_fast(
    drive_debug_observer_t *self,
    const drive_debug_observer_fast_input_t *input
)
{
    const foc_output_t *foc;
    const speed_controller_output_t *speed_controller;
    float inverse_pole_pairs;

    if ((self == NULL) || !self->is_initialized || (input == NULL) ||
        (input->i_abc == NULL) ||
        (input->rotor_feedback == NULL) || (input->motor_control == NULL) ||
        (input->duty == NULL) || (input->speed_control == NULL) ||
        (input->pole_pairs == 0U)) {
        return;
    }

    inverse_pole_pairs = 1.0f / (float)input->pole_pairs;
    foc = &input->motor_control->foc;
    speed_controller = &input->speed_control->speed_controller;

    ++self->snapshot_sequence;
    __DMB();

    self->snapshot.fast_loop_count = input->fast_loop_count;
    self->snapshot.fast_loop_body_cycles = input->fast_loop_body_cycles;
    self->snapshot.fast_loop_body_cycles_max =
        input->fast_loop_body_cycles_max;
    self->snapshot.fault_mask = input->fault_mask;
    self->snapshot.mode = input->mode;
    self->snapshot.drive_state = input->drive_state;
    self->snapshot.i_a_a = input->i_abc->a;
    self->snapshot.i_b_a = input->i_abc->b;
    self->snapshot.i_c_a = input->i_abc->c;
    self->snapshot.v_dc_v = input->v_dc_v;
    self->snapshot.i_d_ref_a = input->motor_control->i_dq_ref.d;
    self->snapshot.i_q_ref_a = input->motor_control->i_dq_ref.q;
    self->snapshot.i_d_unfiltered_a = foc->i_dq_unfiltered.d;
    self->snapshot.i_q_unfiltered_a = foc->i_dq_unfiltered.q;
    self->snapshot.i_d_a = foc->i_dq_feedback.d;
    self->snapshot.i_q_a = foc->i_dq_feedback.q;
    self->snapshot.i_d_error_a = foc->i_dq_error.d;
    self->snapshot.i_q_error_a = foc->i_dq_error.q;
    self->snapshot.v_d_pi_v = foc->v_dq_pi.d;
    self->snapshot.v_q_pi_v = foc->v_dq_pi.q;
    self->snapshot.v_d_feedforward_v = foc->v_dq_feedforward.d;
    self->snapshot.v_q_feedforward_v = foc->v_dq_feedforward.q;
    self->snapshot.v_d_applied_v = foc->v_dq_applied.d;
    self->snapshot.v_q_applied_v = foc->v_dq_applied.q;
    self->snapshot.v_alpha_v = foc->v_alpha_beta_ref.alpha;
    self->snapshot.v_beta_v = foc->v_alpha_beta_ref.beta;
    self->snapshot.duty_a = input->duty->a;
    self->snapshot.duty_b = input->duty->b;
    self->snapshot.duty_c = input->duty->c;
    self->snapshot.theta_e_rad = input->rotor_feedback->theta_e_rad;
    self->snapshot.omega_e_rad_s = input->rotor_feedback->omega_e_rad_s;
    self->snapshot.theta_m_rad_per_electrical_cycle =
        input->rotor_feedback->theta_e_rad * inverse_pole_pairs;
    self->snapshot.omega_m_rad_s =
        input->rotor_feedback->omega_e_rad_s * inverse_pole_pairs;
    if (input->has_sensorless_feedback) {
        /* sin(hall_theta - sensorless_theta)를 atan2/CORDIC 없이 cross product로 계산한다 —
         * 두 각도 모두 호출자가 이미 계산해 둔 cos/sin이다. real_time_execution_budget.md
         * 참고: 이 경로에서 atan2f/cosf/sinf를 호출하면 hard deadline을 넘길 수 있다. */
        self->snapshot.sensorless_cos_theta_hat =
            input->sensorless_cos_theta_hat;
        self->snapshot.sensorless_sin_theta_hat =
            input->sensorless_sin_theta_hat;
        self->snapshot.sensorless_omega_e_rad_s =
            input->sensorless_omega_e_rad_s;
        self->snapshot.sensorless_pll_phase_error =
            input->sensorless_pll_phase_error;
        self->snapshot.sensorless_emf_magnitude_sq_v2 =
            input->sensorless_emf_magnitude_sq_v2;
        self->snapshot.sensorless_pll_phase_error_abs_filtered =
            input->sensorless_pll_phase_error_abs_filtered;
        self->snapshot.sensorless_angle_error_sin =
            (input->hall_sin_theta * input->sensorless_cos_theta_hat) -
            (input->hall_cos_theta * input->sensorless_sin_theta_hat);
        self->snapshot.sensorless_speed_error_rad_s =
            input->rotor_feedback->omega_e_rad_s -
            input->sensorless_omega_e_rad_s;
    } else {
        self->snapshot.sensorless_cos_theta_hat = 0.0f;
        self->snapshot.sensorless_sin_theta_hat = 0.0f;
        self->snapshot.sensorless_omega_e_rad_s = 0.0f;
        self->snapshot.sensorless_pll_phase_error = 0.0f;
        self->snapshot.sensorless_emf_magnitude_sq_v2 = 0.0f;
        self->snapshot.sensorless_pll_phase_error_abs_filtered = 0.0f;
        self->snapshot.sensorless_angle_error_sin = 0.0f;
        self->snapshot.sensorless_speed_error_rad_s = 0.0f;
    }
    self->snapshot.has_sensorless_feedback =
        input->has_sensorless_feedback;
    self->snapshot.sensorless_has_valid_speed =
        input->sensorless_has_valid_speed;
    self->snapshot.sensorless_is_locked =
        input->has_sensorless_feedback && input->sensorless_is_locked;
    self->snapshot.omega_m_ref_rad_s =
        input->speed_control->omega_m_ref_limited_rad_s;
    self->snapshot.omega_m_feedback_rad_s =
        input->speed_control->omega_m_feedback_rad_s;
    self->snapshot.omega_m_feedback_filtered_rad_s =
        speed_controller->omega_m_feedback_filtered_rad_s;
    self->snapshot.omega_m_error_rad_s =
        speed_controller->omega_m_error_rad_s;
    self->snapshot.speed_i_q_ref_a = speed_controller->i_q_ref;
    self->snapshot.has_valid_angle = input->rotor_feedback->has_valid_angle;
    self->snapshot.has_valid_speed = input->rotor_feedback->has_valid_speed;
    self->snapshot.has_valid_phase_current = input->has_valid_phase_current;
    self->snapshot.is_voltage_saturated = foc->is_voltage_saturated;
    self->snapshot.is_current_reference_rate_limited =
        input->motor_control->is_current_reference_rate_limited;
    self->snapshot.is_current_reference_saturated =
        input->motor_control->is_current_reference_saturated;
    self->snapshot.is_speed_i_q_ref_saturated =
        speed_controller->is_i_q_ref_saturated;

    __DMB();
    ++self->snapshot_sequence;
}
