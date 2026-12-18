/**
 * @file sensorless_config.c
 * @brief EEMF observer와 PLL의 compile-time gain 정의.
 * @ingroup config_sensorless
 */

#include "sensorless_config.h"

/** ADC fast loop 주기 [s]. F28P55x는 20 kHz PWM마다 한 번 sampling한다 [U-2026-11-30].
 *  G474(40 kHz)의 25 µs에서 바꿨다. 아래 gain은 연속시간 설계값이라 그대로 두었다 [C]:
 *  current_gain x Ts = 0.23, omega_n x Ts = 0.13으로 forward Euler 이산화에 여유가 있다.
 *  20 kHz에서 관측기 수렴을 실측으로 다시 확인한다 (확인 필요). */
#define SENSORLESS_CONFIG_SAMPLING_PERIOD_S (50.0e-6f)

/* omega_n = 2*pi*400 rad/s, zeta = 1.0. 오차 동역학의 특성방정식은
 * s^2 + (Rs/Ld + current_gain)*s - emf_gain/Ld = 0 이므로 (도출: eemf_observer.h 모델과
 * err = i_meas - i_hat, d(e_hat)/dt = emf_gain*err 정의를 대입해 오차 상태공간 A행렬의
 * det(sI-A) 계산), s^2+2*zeta*omega_n*s+omega_n^2 형태와 맞추려면
 *   current_gain = 2*zeta*omega_n - Rs/Ld = 5026.55 - 400.00
 *   emf_gain      = -Ld*omega_n^2          = -(147.5e-6 * 2513.27^2)
 * 즉 emf_gain은 반드시 음수다 (부호를 반대로 두면 관측기가 발산한다 —
 * tests/test_eemf_observer.c가 이 부호를 검증한다).
 * Rs = 0.059 Ohm, Ld = 147.5e-6 H (현재 drive_parameters_t 기본값과 일치). */
const eemf_observer_config_t sensorless_config_eemf_observer = {
    .stator_resistance_ohm = 0.059f,
    .apparent_inductance_h = 147.5e-6f,
    .current_gain = 4626.55f,
    .emf_gain = -931.70f,
    .sampling_period_s = SENSORLESS_CONFIG_SAMPLING_PERIOD_S,
};

/* omega_n = 2*pi*25 rad/s, zeta = 0.707.
 * kp = 2*zeta*omega_n = 222.12, ki = omega_n^2 = 24674.0
 * anti_windup_gain_per_s = ki/kp (pi_controller.h 권장 초기값).
 * 50 Hz 고유진동수에서 관찰된 추정속도 진동을 비교하기 위한 shadow 시험값이다.
 * 정·역회전, 가감속, 부하 변화에서 각도 추종 검증 전까지 최종 계수가 아니다. */
const pll_config_t sensorless_config_pll = {
    .speed_pi = {
        .kp = 222.12f,
        .ki = 24674.0f,
        .anti_windup_gain_per_s = 111.1f,
        .sampling_period_s = SENSORLESS_CONFIG_SAMPLING_PERIOD_S,
        /* 3000 rpm(약 1257 rad/s) 목표로의 큰 step 응답도 zeta=0.707 overshoot(~4%) 동안
         * saturation에 걸려 anti-windup 회복이 느려지지 않도록 여유를 둔다. 최종 안전
         * speed 상한은 이 값이 아니라 App/selector 계층에서 별도로 강제한다. */
        .output_min = -2500.0f,
        .output_max = 2500.0f,
    },
    .min_emf_magnitude_v = 0.5f,
    .sampling_period_s = SENSORLESS_CONFIG_SAMPLING_PERIOD_S,
};

/* 2026-10-27 board 측정에서 추정 EMF는 약 0.0162 Wb * omega_e에 dead-time 전압오차로 인한
 * 속도 무관 offset 약 1.1-1.3 V(약 40 W 부하까지 확인)가 더해졌다. 3.5/3.0 V는 약 340/280 rpm에
 * 해당하며, 정지 상태 offset과 기동 transient의 EMF 봉우리(약 2.1-3.3 V)보다 높다. 정상상태
 * filtered |phase_error|는 약 0.03-0.08이므로 0.2/0.35에 margin을 두고, 100 ms 진입 dwell로
 * 기동 transient의 짧은 정렬을 거른다. 1 kHz scheduler에서 호출한다. */
const pll_lock_config_t sensorless_config_pll_lock = {
    .enter_emf_magnitude_v = 3.5f,
    .exit_emf_magnitude_v = 3.0f,
    .enter_phase_error = 0.2f,
    .exit_phase_error = 0.35f,
    .phase_error_filter_time_constant_s = 0.01f,
    .enter_dwell_s = 0.1f,
    .exit_dwell_s = 0.002f,
    .update_period_s = 0.001f,
};

/* 2026-10-27 board shadow 시험에서 lock 상태의 Hall 대비 각도 오차는 평균 약 1°, 리플 약 ±3-4°,
 * Hall edge-to-edge 속도 리플은 약 ±4%였다. 진입은 그 약 2-3배(10°, 15%)로, 복귀는 다시 그 2배
 * (20°, 30%)로 둔다. 20°는 fast path가 매 tick 즉시 거부하는 기준이기도 하다. 200 ms 진입 dwell은
 * lock 진입 dwell(100 ms) 뒤에 한 번 더 안정성을 확인한다. 1 kHz scheduler에서 호출한다. */
const rotor_feedback_selector_config_t sensorless_config_rotor_feedback_selector = {
    .enter_angle_error_rad = 0.174532925f,
    .exit_angle_error_rad = 0.349065850f,
    .enter_speed_error_ratio = 0.15f,
    .exit_speed_error_ratio = 0.3f,
    .enter_dwell_s = 0.2f,
    .exit_dwell_s = 0.005f,
    .update_period_s = 0.001f,
};

/* Seed와 재-seed 기준은 기계 약 100 rpm(전기 40 rad/s) 이상의 Hall 속도로 한다. 기동 직후 rotor가
 * 반대 방향으로 잠깐 움찔하는 구간의 Hall 속도로 seed하면 PLL이 거울상 해에 갇힌다(2026-10-27 board
 * 역방향 시험). 50%/50 ms는 정상 추종(속도 오차 수 %)과 가감속 transient를 충분히 넘는 값이다.
 * 1 kHz scheduler에서 호출한다. */
const pll_reseed_config_t sensorless_config_pll_reseed = {
    .min_reference_omega_e_rad_s = 40.0f,
    .max_speed_error_ratio = 0.5f,
    .dwell_s = 0.05f,
    .update_period_s = 0.001f,
};
