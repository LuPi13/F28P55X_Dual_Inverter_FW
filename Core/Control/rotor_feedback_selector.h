/**
 * @file rotor_feedback_selector.h
 * @brief Hall과 sensorless PLL 중 FOC angle source를 고르는 selector public interface.
 * @ingroup control_rotor_feedback_selector
 */

#ifndef CONTROL_ROTOR_FEEDBACK_SELECTOR_H
#define CONTROL_ROTOR_FEEDBACK_SELECTOR_H

#include <stdbool.h>
#include <stdint.h>

/**
 * @defgroup control_rotor_feedback_selector Rotor-feedback selector
 * @brief EEMF rollout 6단계: Hall을 기준으로 검증된 sensorless 각도를 FOC angle source로 쓸지 판정한다.
 *
 * @par 판정
 * Hall에서 sensorless로 넘어가려면 다음 조건이 `enter_dwell_s` 동안 연속으로 성립해야 한다.
 * - 외부 enable이 켜져 있다.
 * - PLL lock detector가 lock 상태다.
 * - Hall 속도가 유효하다.
 * - Hall 대비 각도 오차가 `enter_angle_error_rad` 이내다.
 * - 속도 오차 비율이 `enter_speed_error_ratio` 이내다.
 *
 * Sensorless 상태에서 Hall로 돌아오는 경우는 두 가지다.
 * - **즉시 복귀:** enable 해제, unlock, Hall 속도 무효, fast path가 보고한 각도 거부.
 * - **dwell 뒤 복귀:** 각도 오차가 `exit_angle_error_rad`를 넘거나 속도 오차 비율이
 *   `exit_speed_error_ratio`를 넘는 상태가 `exit_dwell_s` 동안 연속으로 성립.
 *
 * @par 각도 오차 표현
 * 각도 오차는 `cos(theta_hall - theta_sensorless)`로 받는다. 같은 크기 오차를 cosine으로 비교하므로
 * atan2가 필요 없고, PLL의 180도 반대편 평형(cos < 0)도 자연히 거부한다.
 *
 * @par 실행 특성
 * HAL/CORDIC/libm을 hot path에서 호출하지 않는다. rotor_feedback_selector_update()는 느린
 * scheduler(현재 1 kHz)에서 호출한다. Fast path는 `source` field를 단일 접근으로 읽고,
 * rotor_feedback_selector_is_angle_acceptable_fast()로 매 tick 각도를 재확인한다.
 * 이 module은 FOC/PWM을 직접 호출하지 않는다.
 * @{
 */

/**
 * @brief FOC가 사용할 rotor angle source.
 */
typedef enum {
    ROTOR_FEEDBACK_SOURCE_HALL = 0, /**< Hall estimator 각도/속도. 기본값. */
    ROTOR_FEEDBACK_SOURCE_SENSORLESS /**< EEMF observer + PLL 각도/속도. */
} rotor_feedback_source_t;

/**
 * @brief Selector 함수의 실행 결과.
 */
typedef enum {
    ROTOR_FEEDBACK_SELECTOR_STATUS_OK = 0,           /**< 요청한 처리를 완료함. */
    ROTOR_FEEDBACK_SELECTOR_STATUS_INVALID_ARGUMENT, /**< NULL 인자. */
    ROTOR_FEEDBACK_SELECTOR_STATUS_INVALID_CONFIG,   /**< 범위/순서 조건을 만족하지 않는 설정. */
    ROTOR_FEEDBACK_SELECTOR_STATUS_INVALID_STATE     /**< 초기화되지 않은 instance. */
} rotor_feedback_selector_status_t;

/**
 * @brief 전환 허용 오차와 dwell 설정.
 *
 * `0 < enter_angle_error_rad <= exit_angle_error_rad < pi/2`,
 * `0 < enter_speed_error_ratio <= exit_speed_error_ratio`이어야 한다.
 */
typedef struct {
    float enter_angle_error_rad;   /**< 전환에 허용하는 Hall 대비 전기각 오차 [rad]. */
    float exit_angle_error_rad;    /**< 이 초과면 Hall 복귀 조건 [rad]. Fast path 즉시 거부 기준이기도 하다. */
    float enter_speed_error_ratio; /**< 전환에 허용하는 `|omega_sl - omega_hall| / |omega_hall|`. */
    float exit_speed_error_ratio;  /**< 이 초과면 Hall 복귀 조건. */
    float enter_dwell_s;           /**< 전환 조건이 연속 유지되어야 하는 시간 [s], 0 이상. */
    float exit_dwell_s;            /**< 오차 복귀 조건이 연속 유지되어야 하는 시간 [s], 0 이상. */
    float update_period_s;         /**< rotor_feedback_selector_update() 고정 호출 주기 [s], 0보다 큼. */
} rotor_feedback_selector_config_t;

/**
 * @brief 한 판정 주기의 입력.
 */
typedef struct {
    bool is_sensorless_enabled;      /**< 외부(debug/command)가 sensorless angle 사용을 허용했으면 true. */
    bool is_sensorless_locked;       /**< PLL lock detector 결과. */
    bool is_angle_rejected_fast;     /**< 직전 판정 이후 fast path가 각도 오차로 sensorless를 거부했으면 true. */
    bool has_valid_hall_speed;       /**< Hall 속도가 유효하면 true. */
    float angle_error_cos;           /**< `cos(theta_hall - theta_sensorless)`, `[-1, 1]`. */
    float hall_omega_e_rad_s;        /**< Hall signed 전기각속도 [rad/s]. */
    float sensorless_omega_e_rad_s;  /**< PLL signed 전기각속도 [rad/s]. */
} rotor_feedback_selector_input_t;

/**
 * @brief Selector 설정과 runtime을 보관하는 instance.
 *
 * 최초 사용 전 rotor_feedback_selector_init()을 호출하고, 이후 내부 field를 직접 변경하지 않는다.
 * `source`는 fast path가 단일 접근으로 읽는다.
 */
typedef struct {
    rotor_feedback_selector_config_t config; /**< 초기화 시 검증한 configuration. */
    float enter_angle_error_cos;  /**< 미리 계산한 `cos(enter_angle_error_rad)`. */
    float exit_angle_error_cos;   /**< 미리 계산한 `cos(exit_angle_error_rad)`. */
    uint32_t enter_dwell_samples; /**< 진입 dwell을 update 횟수로 환산한 값, 1 이상. */
    uint32_t exit_dwell_samples;  /**< 오차 복귀 dwell을 update 횟수로 환산한 값, 1 이상. */
    uint32_t transition_count;    /**< 현재 상태를 바꾸는 조건이 연속 성립한 update 횟수. */
    uint32_t fallback_count;      /**< Sensorless에서 Hall로 복귀한 누적 횟수(진단용). */
    volatile rotor_feedback_source_t source; /**< 현재 FOC angle source. */
    bool is_initialized;          /**< rotor_feedback_selector_init() 완료 여부. */
} rotor_feedback_selector_t;

/**
 * @brief Selector를 설정하고 Hall source로 초기화한다.
 *
 * @param[out] self 초기화할 instance.
 * @param[in] config 전환 허용 오차, dwell, 호출 주기.
 *
 * @retval ROTOR_FEEDBACK_SELECTOR_STATUS_OK 초기화 완료.
 * @retval ROTOR_FEEDBACK_SELECTOR_STATUS_INVALID_ARGUMENT self 또는 config가 NULL임.
 * @retval ROTOR_FEEDBACK_SELECTOR_STATUS_INVALID_CONFIG 설정 범위/순서 위반.
 */
rotor_feedback_selector_status_t rotor_feedback_selector_init(
    rotor_feedback_selector_t *self,
    const rotor_feedback_selector_config_t *config
);

/**
 * @brief Configuration을 유지하면서 Hall source로 되돌린다.
 *
 * @param[in,out] self 초기화된 instance.
 *
 * @retval ROTOR_FEEDBACK_SELECTOR_STATUS_OK Reset 완료.
 * @retval ROTOR_FEEDBACK_SELECTOR_STATUS_INVALID_ARGUMENT self가 NULL임.
 * @retval ROTOR_FEEDBACK_SELECTOR_STATUS_INVALID_STATE self가 초기화되지 않음.
 */
rotor_feedback_selector_status_t rotor_feedback_selector_reset(
    rotor_feedback_selector_t *self
);

/**
 * @brief 한 판정 주기를 수행하고 새 source를 반환한다.
 *
 * @param[in,out] self 초기화된 instance.
 * @param[in] input 이번 주기의 lock/오차/속도 입력.
 *
 * @pre 실제 호출 간격은 config의 `update_period_s`와 일치해야 한다.
 * @return 갱신 뒤 source. self/input이 NULL이거나 초기화되지 않았으면 HALL.
 */
rotor_feedback_source_t rotor_feedback_selector_update(
    rotor_feedback_selector_t *self,
    const rotor_feedback_selector_input_t *input
);

/**
 * @brief Fast path에서 이번 tick의 sensorless 각도를 써도 되는지 확인한다.
 *
 * @param[in] self 초기화된 instance.
 * @param[in] angle_error_cos `cos(theta_hall - theta_sensorless)`.
 * @return `angle_error_cos >= cos(exit_angle_error_rad)`이면 true.
 * @note 인자를 검사하지 않는다. 40 kHz fast path 전용이다.
 */
static inline bool rotor_feedback_selector_is_angle_acceptable_fast(
    const rotor_feedback_selector_t *self,
    float angle_error_cos
)
{
    return angle_error_cos >= self->exit_angle_error_cos;
}

/** @} */

#endif /* CONTROL_ROTOR_FEEDBACK_SELECTOR_H */
