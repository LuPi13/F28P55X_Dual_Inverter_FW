/**
 * @file pll.h
 * @brief Extended-EMF vector로 전기각/각속도를 추종하는 discrete PLL public interface.
 * @ingroup control_pll
 */

#ifndef CONTROL_PLL_H
#define CONTROL_PLL_H

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "pi_controller.h"
#include "vector_types.h"

/**
 * @defgroup control_pll PLL
 * @brief `eemf_observer`가 추정한 extended-EMF vector로 전기각을 추종하는 discrete PLL.
 *
 * @par 각도 표현
 * 이 module은 내부 각도를 scalar radian이 아니라 discrete rotator
 * `(cos_theta_hat, sin_theta_hat)` 쌍으로 표현한다. 매 update마다
 * `omega_e_hat * Ts`만큼의 작은 회전을 2차 Taylor 근사로 직접 곱해 rotator를 전진시키고,
 * 그 뒤 단위원으로 재정규화한다. **CORDIC이나 다른 transcendental 호출을 hot path에 두지
 * 않는다** — `sin_theta_hat`/`cos_theta_hat`은 transform_park()/transform_inverse_park()가
 * 바로 소비할 수 있는 형식이다.
 *
 * `theta_e_rad` scalar가 필요하면(예: debug snapshot 비교) pll_get_theta_e_rad()로 그때만
 * 변환한다. 이 변환은 hot path 예산에 포함하지 않는 별도 rate-gated 경로에서만 호출한다.
 *
 * @par Phase detector
 * `eemf_observer`의 정의(`e_alpha = -sin(theta_e)*E`, `e_beta = cos(theta_e)*E`)에서 E는
 * `omega_e`의 부호를 갖는다. 따라서 `-(e_alpha*cos_theta_hat + e_beta*sin_theta_hat)/|E|
 * == sign(omega_e)*sin(theta_e - theta_hat)`이다. 이 값을 그대로 PI에 넣으면 역방향(omega_e < 0)
 * 에서 feedback 부호가 뒤집혀 `theta_hat = theta_e + pi`가 안정 평형이 된다(board 역방향 시험과
 * host test로 확인). 그래서 추정 속도 `omega_e_hat`의 부호를 곱해 정·역방향 모두
 * `sin(theta_e - theta_hat)`이 되게 한다. 작은 오차에서 `(theta_e - theta_hat)`에 근사한다.
 *
 * @code
 * magnitude = sqrt(e_alpha_hat^2 + e_beta_hat^2)
 * phase_error = -sign(omega_e_hat) * (e_alpha_hat*cos_theta_hat + e_beta_hat*sin_theta_hat) / magnitude
 * @endcode
 *
 * `omega_e_hat`의 부호가 실제와 같아야 하므로 seed 속도는 부호를 포함해야 한다. 0 rpm 근처에서
 * 부호가 바뀌는 구간은 EMF가 작아 lock 범위 밖이다. `omega_e_hat == 0`은 정방향으로 취급한다.
 *
 * `magnitude`가 config의 `min_emf_magnitude_v` 미만이면(저속 등) 이번 update는 PI를
 * 전진시키지 않고 직전 상태를 유지하며 `has_valid_speed`를 false로 보고한다. 이 임계값은
 * 최종 lock/unlock 정책이 아니라 0으로 나누기를 막고 EMF가 무의미한 구간에서 PI가 노이즈로
 * windup하지 않게 하는 최소 안전장치다.
 *
 * @par Lock 판정
 * `has_valid_speed`는 이번 sample의 EMF 크기만 보므로 PLL이 실제 rotor를 추종하는지 보증하지
 * 않는다. `is_locked`는 다음 두 조건으로 판정한다.
 * - EMF 크기 hysteresis: `enter_emf_magnitude_v` 이상이면 진입, `exit_emf_magnitude_v` 미만이면 이탈.
 * - `|phase_error|`의 1차 저역통과값 hysteresis: `enter_phase_error` 이하이면 진입,
 *   `exit_phase_error` 초과이면 이탈.
 *
 * Unlock 상태에서는 두 진입 조건이 `enter_dwell_s` 동안 연속으로 성립해야 lock된다. Lock 상태에서는
 * 이탈 조건 중 하나가 `exit_dwell_s` 동안 연속으로 성립하면 unlock된다. EMF가 `min_emf_magnitude_v`
 * 미만인 sample에서는 filtered phase error를 최악값 1로 둔다. EMF threshold에는 inverter dead-time
 * 전압오차가 만드는 속도 무관 EMF offset을 고려한 margin이 필요하다(`sensorless_config.c` 참고).
 * 이 판정은 shadow 진단과 향후 rotor-feedback selector의 입력이며, 이 module이 FOC angle source를
 * 바꾸지는 않는다.
 *
 * Lock 판정은 40 kHz PLL update와 분리한 pll_lock_detector가 느린 주기(현재 1 kHz scheduler)에서
 * 수행한다. Fast path는 매 update마다 `update_count`만 증가시킨다. Detector는 PLL의 최신 output
 * field를 직접 읽는다. 각 field 읽기는 32-bit 이하 단일 접근이지만, 여러 field가 같은 update에서 온
 * 값이라는 보장은 없다. 인접 25 us sample이 섞여도 lock 판정 결과는 달라지지 않으므로 이를 허용한다.
 * `update_count`가 직전 detector 주기와 같으면 PLL이 멈춘 것으로 보고(PWM 정지, fault 등) 즉시
 * unlock한다.
 *
 * @par 180도 phase ambiguity
 * `sin(theta_true - theta_hat)` 위상검출기는 `theta_hat = theta_true`와
 * `theta_hat = theta_true + pi` 모두에서 0이 된다. 부호를 보정한 위상검출기에서는 전자만 안정
 * 평형이다. 후자는 불안정 평형이므로 정상 운전에서 머무르지 않는다. pll_resolve_polarity()는
 * 절대 기준과 비교하는 도구로 남겨 두지만 firmware fast/debug 경로에서는 호출하지 않는다.
 * 진단 경로가 estimator state를 바꾸면, debug 설정에 따라 sensorless 각도가 달라지기 때문이다.
 *
 * @par 실행 특성
 * HAL/CORDIC에 의존하지 않으며 동적 할당을 사용하지 않는다. fast-loop/ISR에서 호출할 수 있다.
 * @{
 */

/**
 * @brief PLL 함수의 실행 결과.
 */
typedef enum {
    PLL_STATUS_OK = 0,           /**< 요청한 처리를 정상적으로 완료함. */
    PLL_STATUS_INVALID_ARGUMENT, /**< NULL 또는 유한하지 않은 runtime 값. */
    PLL_STATUS_INVALID_CONFIG,   /**< PI gain, 출력 범위, 주기 또는 threshold가 유효하지 않음. */
    PLL_STATUS_INVALID_STATE,    /**< 초기화되지 않은 instance를 사용함. */
    PLL_STATUS_NUMERIC_ERROR     /**< 계산 결과가 float의 유한 범위를 벗어남. */
} pll_status_t;

/**
 * @brief PLL lock/unlock 판정 설정.
 *
 * `exit_emf_magnitude_v <= enter_emf_magnitude_v`, `0 < enter_phase_error <= exit_phase_error <= 1`
 * 이어야 한다. `exit_emf_magnitude_v`는 대상 PLL의 `min_emf_magnitude_v` 이상으로 둔다(그 미만에서는
 * phase error가 무효다).
 */
typedef struct {
    float enter_emf_magnitude_v; /**< Lock 진입에 필요한 `|e_hat|` 하한 [V]. */
    float exit_emf_magnitude_v;  /**< 이 미만의 `|e_hat|`은 unlock 조건 [V]. */
    float enter_phase_error;     /**< Lock 진입에 허용하는 filtered `|phase_error|` 상한 (무차원, sin 값). */
    float exit_phase_error;      /**< 이 초과의 filtered `|phase_error|`는 unlock 조건 (무차원, sin 값). */
    float phase_error_filter_time_constant_s; /**< `|phase_error|` 1차 저역통과 시정수 [s], 0보다 큼. */
    float enter_dwell_s;         /**< 진입 조건이 연속 유지되어야 하는 시간 [s], 0 이상. */
    float exit_dwell_s;          /**< 이탈 조건이 연속 유지되어야 하는 시간 [s], 0 이상. */
    float update_period_s;       /**< pll_lock_detector_update()의 고정 호출 주기 [s], 0보다 큼. */
} pll_lock_config_t;

/**
 * @brief Speed-loop PI 설정과 EMF 유효성 임계값.
 */
typedef struct {
    pi_controller_config_t speed_pi; /**< Phase-error -> omega_e_hat PI. output_min/max가 속도 한계. */
    float min_emf_magnitude_v;       /**< 이 미만의 `|e_hat|`은 무효로 취급 [V], 0 이상. */
    float sampling_period_s;         /**< pll_update()의 고정 호출 주기 [s], 0보다 큼. */
} pll_config_t;

/**
 * @brief 한 update에서 계산한 추정 각도/속도 snapshot.
 */
typedef struct {
    float cos_theta_hat; /**< 추정 전기각의 cosine. */
    float sin_theta_hat; /**< 추정 전기각의 sine. */
    float omega_e_rad_s; /**< Signed 추정 전기각속도 [rad/s]. */
    float phase_error; /**< 이번 update의 방향 보정된 정규화 PLL PI 입력, 약 `sin(theta - theta_hat)`. EMF가 무효면 0. */
    float emf_magnitude_sq_v2; /**< 이번 update의 추정 EMF 크기 제곱 [V^2]. */
    bool has_valid_speed; /**< 이번 update에서 `|e_hat|`이 threshold 이상이었으면 true. */
} pll_output_t;

/**
 * @brief PLL 설정과 rotator/PI runtime을 보관하는 instance.
 *
 * 최초 사용 전 pll_init()을 호출하고, 이후 내부 field를 직접 변경하지 않는다.
 */
typedef struct {
    pll_config_t config;      /**< 초기화 시 검증한 configuration. */
    pi_controller_t speed_pi; /**< Phase-error -> omega_e_hat PI runtime state. */
    pll_output_t output;      /**< 가장 최근에 완성된 추정 결과. */
    float min_emf_magnitude_sq_v2; /**< 미리 계산한 `min_emf_magnitude_v^2` — fast path가 sqrtf 없이 비교. */
    uint32_t update_count;    /**< pll_update_fast() 누적 호출 횟수(wrap 허용). Lock detector의 정지 감지용. */
    bool is_initialized;      /**< pll_init() 완료 여부. */
} pll_t;

/**
 * @brief PLL 거울상(반대 부호 속도) 고착을 감지해 재-seed를 요청하는 monitor 설정.
 *
 * Seed 속도의 부호가 실제와 반대이면 observer와 PLL은 `omega_e_hat ~= -omega_e`인 거울상 해에
 * 안정적으로 머무를 수 있다(host 시뮬레이션과 board 역방향 시험으로 확인). 위상검출기만으로는
 * 빠져나오지 못하므로, 절대 속도 기준(Hall)과 비교해 재-seed를 요청한다.
 */
typedef struct {
    float min_reference_omega_e_rad_s; /**< 비교·seed에 쓰는 기준 속도 크기 하한 [rad/s], 0 이상. */
    float max_speed_error_ratio;       /**< `|omega_hat - omega_ref| / |omega_ref|` 허용 상한, 0보다 큼. */
    float dwell_s;                     /**< 불일치가 연속 유지되어야 재-seed를 요청하는 시간 [s], 0 이상. */
    float update_period_s;             /**< pll_reseed_monitor_update() 고정 호출 주기 [s], 0보다 큼. */
} pll_reseed_config_t;

/**
 * @brief PLL 재-seed monitor runtime.
 *
 * 최초 사용 전 pll_reseed_monitor_init()을 호출하고, 이후 내부 field를 직접 변경하지 않는다.
 */
typedef struct {
    pll_reseed_config_t config;  /**< 초기화 시 검증한 configuration. */
    uint32_t dwell_samples;      /**< dwell을 update 횟수로 환산한 값, 1 이상. */
    uint32_t mismatch_count;     /**< 불일치가 연속 성립한 update 횟수. */
    uint32_t request_count;      /**< 재-seed를 요청한 누적 횟수(진단용). */
    bool is_initialized;         /**< pll_reseed_monitor_init() 완료 여부. */
} pll_reseed_monitor_t;

/**
 * @brief PLL lock/unlock 판정 runtime을 보관하는 instance.
 *
 * 최초 사용 전 pll_lock_detector_init()을 호출하고, 이후 내부 field를 직접 변경하지 않는다.
 * `is_locked`와 `phase_error_abs_filtered`는 다른 context에서 읽어도 된다(단일 field 접근).
 */
typedef struct {
    pll_lock_config_t config;        /**< 초기화 시 검증한 configuration. */
    float enter_emf_magnitude_sq_v2; /**< 미리 계산한 `enter_emf_magnitude_v^2`. */
    float exit_emf_magnitude_sq_v2;  /**< 미리 계산한 `exit_emf_magnitude_v^2`. */
    float phase_error_filter_gain;   /**< `|phase_error|` 저역통과 계수 `T / (tau + T)`. */
    uint32_t enter_dwell_samples;    /**< 진입 dwell을 update 횟수로 환산한 값, 1 이상. */
    uint32_t exit_dwell_samples;     /**< 이탈 dwell을 update 횟수로 환산한 값, 1 이상. */
    uint32_t transition_count;       /**< 현재 상태를 바꾸는 조건이 연속 성립한 update 횟수. */
    uint32_t last_pll_update_count;  /**< 직전 detector update에서 읽은 PLL `update_count`. */
    bool has_pll_update_reference;   /**< `last_pll_update_count`가 유효하면 true. */
    float phase_error_abs_filtered;  /**< `|phase_error|`의 1차 저역통과값, `[0, 1]`. EMF 무효 또는 PLL 정지 시 1. */
    bool is_locked;                  /**< Lock 판정 결과. 초기화/reset 직후 false. */
    bool is_initialized;             /**< pll_lock_detector_init() 완료 여부. */
} pll_lock_detector_t;

/**
 * @brief PLL을 설정하고 rotator를 `theta_e = 0`으로 초기화한다.
 *
 * @param[out] self 초기화할 PLL instance.
 * @param[in] config Speed PI 설정과 EMF 유효성 임계값.
 *
 * @post 성공하면 `cos_theta_hat = 1`, `sin_theta_hat = 0`, `omega_e_rad_s = 0`이다.
 *
 * @retval PLL_STATUS_OK 초기화 완료.
 * @retval PLL_STATUS_INVALID_ARGUMENT self 또는 config가 NULL임.
 * @retval PLL_STATUS_INVALID_CONFIG 내부 PI 초기화 실패, threshold가 음수/비유한이거나
 *         sampling_period_s가 0 이하/비유한임.
 */
pll_status_t pll_init(pll_t *self, const pll_config_t *config);

/**
 * @brief Configuration을 유지하면서 rotator와 PI 상태를 초기 값으로 되돌린다.
 *
 * @param[in,out] self 초기화된 PLL instance.
 *
 * @retval PLL_STATUS_OK Runtime state reset 완료.
 * @retval PLL_STATUS_INVALID_ARGUMENT self가 NULL임.
 * @retval PLL_STATUS_INVALID_STATE self가 초기화되지 않음.
 */
pll_status_t pll_reset(pll_t *self);

/**
 * @brief 이미 계산된 cos/sin으로 rotator와 speed PI를 warm-start한다. Trig 호출 없음.
 *
 * @param[in,out] self 초기화된 PLL instance.
 * @param[in] cos_theta 근사 전기각의 cosine (예: Hall 경로가 CORDIC으로 이미 계산한 값).
 * @param[in] sin_theta 같은 각도의 sine.
 * @param[in] omega_e_rad_s 근사 전기각속도 [rad/s].
 *
 * @post rotator는 `(cos_theta, sin_theta)`가 되고 내부 speed PI는 `pi_controller_seed()`로
 *       `omega_e_rad_s`에서 시작한다.
 * @note CORDIC/libm을 호출하지 않으므로 hot path(ISR)에서 안전하게 호출할 수 있다 —
 *       호출자가 cos/sin을 준비해서 넘긴다.
 *
 * @retval PLL_STATUS_OK Seed 완료.
 * @retval PLL_STATUS_INVALID_ARGUMENT self가 NULL이거나 입력이 유한하지 않음.
 * @retval PLL_STATUS_INVALID_STATE self가 초기화되지 않음.
 */
pll_status_t pll_seed_from_rotator(
    pll_t *self,
    float cos_theta,
    float sin_theta,
    float omega_e_rad_s
);

/**
 * @brief 외부 각도/속도 근사값(예: Hall estimator)으로 rotator와 speed PI를 warm-start한다.
 *
 * @param[in,out] self 초기화된 PLL instance.
 * @param[in] theta_e_rad 근사 전기각 [rad]. 범위를 요구하지 않으며 내부에서 rotator로 변환한다.
 * @param[in] omega_e_rad_s 근사 전기각속도 [rad/s].
 *
 * @post `pll_seed_from_rotator(self, cosf(theta_e_rad), sinf(theta_e_rad), omega_e_rad_s)`와 같다.
 * @warning `sinf()`/`cosf()`(libm)를 호출한다 — hot path(ISR)에서 호출하지 않는다. 이미 cos/sin이
 *          있다면(Hall 경로가 CORDIC으로 계산해 둔 값 등) `pll_seed_from_rotator()`를 사용한다.
 *          Host test처럼 target 제약이 없는 호출자를 위한 편의 함수다.
 *
 * @retval PLL_STATUS_OK Seed 완료.
 * @retval PLL_STATUS_INVALID_ARGUMENT self가 NULL이거나 입력이 유한하지 않음.
 * @retval PLL_STATUS_INVALID_STATE self가 초기화되지 않음.
 */
pll_status_t pll_seed(
    pll_t *self,
    float theta_e_rad,
    float omega_e_rad_s
);

/**
 * @brief EEMF observer가 추정한 extended-EMF vector로 rotator를 한 주기 추종시킨다.
 *
 * @param[in,out] self 초기화된 PLL instance.
 * @param[in] e_alpha_beta_hat `eemf_observer`가 추정한 extended-EMF [V].
 * @param[out] output 성공 시 갱신된 추정 각도/속도 snapshot.
 *
 * @pre 실제 호출 간격은 config의 sampling_period_s와 일치해야 한다.
 * @note 오류 반환 시 self와 output을 변경하지 않는다.
 *
 * @retval PLL_STATUS_OK Update 완료.
 * @retval PLL_STATUS_INVALID_ARGUMENT NULL 인자 또는 비유한 입력.
 * @retval PLL_STATUS_INVALID_STATE self가 초기화되지 않음.
 * @retval PLL_STATUS_NUMERIC_ERROR 계산 결과가 유한 범위를 벗어남.
 */
pll_status_t pll_update(
    pll_t *self,
    const alpha_beta_t *e_alpha_beta_hat,
    pll_output_t *output
);

/**
 * @brief `1/sqrt(value)`를 bit-hack 초기값 + 1차 Newton-Raphson 보정으로 근사한다.
 * @note Cortex-M4 FPv4-SP-D16에는 NEON의 `VRSQRTE`가 없어 하드웨어 reciprocal-sqrt estimate를
 *       쓸 수 없다 — `VSQRT`(sqrtf) + `VDIV` 조합보다 이 방식이 더 싸다. 1회 Newton 보정의 최대
 *       상대오차는 약 0.17%이며, 이 값은 phase-error 정규화에만 쓰이고(speed PI 입력) 이미
 *       rotator 자체가 2차 Taylor 근사로 전진하므로 그보다 더 엄밀할 필요가 없다. FOC voltage
 *       saturation의 `sqrtf`처럼 정밀도가 중요한 경로에는 이 근사를 재사용하지 않는다.
 * @warning `value`가 음수면 결과를 정의하지 않는다(bit-hack이 지수 bit를 반으로 나누는
 *       연산이라 음수 bit pattern에는 성립하지 않는다). `value == 0`은 유한한(발산하지 않는)
 *       근사값을 반환하므로 안전하다 — 두 제곱의 합인 `magnitude_sq` 호출부에 한해 항상
 *       `value >= 0`이다.
 */
static inline float pll_fast_rsqrt(float value)
{
    int32_t bits;
    float y = value;

    memcpy(&bits, &y, sizeof(bits));
    bits = 0x5f3759df - (bits >> 1);
    memcpy(&y, &bits, sizeof(bits));

    return y * (1.5f - (0.5f * value * y * y));
}

/**
 * @brief 검증된 fast-loop 입력으로 rotator를 최소 연산만 수행해 추종시킨다.
 *
 * @param[in,out] self 초기화된 PLL instance.
 * @param[in] e_alpha_beta_hat 유한함이 보장된 extended-EMF 추정 [V].
 *
 * @pre self는 NULL이 아니고 초기화되어야 한다.
 * @pre 실제 호출 간격은 config의 sampling_period_s와 일치해야 한다.
 * @warning 인자와 결과를 검사하지 않는다. 일반 경로와 unit test는 pll_update()를 사용한다.
 * @note Header의 `static inline`이다 — LTO 없이도 호출부(App 등 다른 TU)에서 인라인되도록
 *       하기 위함이다. `|e_hat|` threshold 비교와 정규화 모두 `sqrtf`/나눗셈 없이
 *       `min_emf_magnitude_sq_v2`(제곱 threshold)와 pll_fast_rsqrt()로 계산한다.
 *
 * @return 갱신된 추정 결과의 읽기 전용 주소. self가 소유하며 다음 update 전까지만 유효하다.
 */
static inline const pll_output_t *pll_update_fast(
    pll_t *self,
    const alpha_beta_t *e_alpha_beta_hat
)
{
    const float ts = self->config.sampling_period_s;
    const float cos_hat = self->output.cos_theta_hat;
    const float sin_hat = self->output.sin_theta_hat;
    const float e_alpha = e_alpha_beta_hat->alpha;
    const float e_beta = e_alpha_beta_hat->beta;
    const float magnitude_sq = (e_alpha * e_alpha) + (e_beta * e_beta);

    float omega_e_hat = self->output.omega_e_rad_s;
    float phase_error = 0.0f;
    bool has_valid_speed = false;

    if (magnitude_sq >= self->min_emf_magnitude_sq_v2) {
        /* e_alpha = -sin(theta_true)*E, e_beta = cos(theta_true)*E 이므로
         * -(e_alpha*cos_hat + e_beta*sin_hat)/E == sin(theta_true)*cos_hat - cos(theta_true)*sin_hat
         * == sin(theta_true - theta_hat), 작은 오차에서 (theta_true - theta_hat)에 근사한다. */
        const float inv_magnitude = pll_fast_rsqrt(magnitude_sq);
        phase_error = -((e_alpha * cos_hat) + (e_beta * sin_hat)) * inv_magnitude;
        /* E는 omega_e의 부호를 가지므로 역방향에서는 부호를 되돌려 theta_hat = theta가 안정점이 되게 한다. */
        if (omega_e_hat < 0.0f) {
            phase_error = -phase_error;
        }
        omega_e_hat = pi_controller_update_fast(&self->speed_pi, phase_error);
        has_valid_speed = true;
    }

    /* CORDIC을 다시 호출하지 않고 작은 회전각의 2차 Taylor 근사로 rotator를 직접 전진시킨다. */
    const float dtheta = omega_e_hat * ts;
    const float cos_d = 1.0f - (0.5f * dtheta * dtheta);
    const float sin_d = dtheta;
    const float next_cos = (cos_hat * cos_d) - (sin_hat * sin_d);
    const float next_sin = (sin_hat * cos_d) + (cos_hat * sin_d);

    /* 1차 Newton 보정으로 단위원 drift를 매 step 되돌린다. */
    const float norm_sq = (next_cos * next_cos) + (next_sin * next_sin);
    const float scale = 1.5f - (0.5f * norm_sq);

    self->output.cos_theta_hat = next_cos * scale;
    self->output.sin_theta_hat = next_sin * scale;
    self->output.omega_e_rad_s = omega_e_hat;
    self->output.phase_error = phase_error;
    self->output.emf_magnitude_sq_v2 = magnitude_sq;
    self->output.has_valid_speed = has_valid_speed;
    ++self->update_count;

    return &self->output;
}

/**
 * @brief 절대 각도 기준(예: Hall)과 비교해 180도 phase ambiguity를 바로잡는다.
 *
 * @param[in,out] self 초기화된 PLL instance.
 * @param[in] reference_cos_theta 절대 기준 각도의 cosine (예: Hall이 이미 계산한 값 재사용).
 * @param[in] reference_sin_theta 같은 각도의 sine.
 *
 * @post 두 각도의 내적 `reference_cos_theta*cos_theta_hat + reference_sin_theta*sin_theta_hat`이
 *       음수면(90도 넘게 어긋나면, 즉 반대편 평형에 가까우면) rotator를 `pi`만큼 뒤집는다. 그 외에는
 *       아무것도 바꾸지 않는다.
 * @note CORDIC/atan2를 호출하지 않는다 — 호출자가 이미 계산한 기준 각도의 sin/cos을 그대로
 *       받는다(Hall 기반 FOC는 매 tick Park 변환용으로 이미 계산해 둔 값이 있다).
 *
 * @retval PLL_STATUS_OK 판정/보정 완료(뒤집었는지 여부와 무관).
 * @retval PLL_STATUS_INVALID_ARGUMENT self가 NULL이거나 입력이 유한하지 않음.
 * @retval PLL_STATUS_INVALID_STATE self가 초기화되지 않음.
 */
pll_status_t pll_resolve_polarity(
    pll_t *self,
    float reference_cos_theta,
    float reference_sin_theta
);

/**
 * @brief 현재 rotator를 `[0, 2*pi)` radian scalar로 변환한다.
 *
 * @param[in] self 초기화된 PLL instance.
 * @return 변환한 전기각 [rad].
 *
 * @pre self는 NULL이 아니고 초기화되어야 한다.
 * @warning `atan2f()`를 사용하며 hot path에서 매 tick 호출하도록 설계하지 않았다. Debug
 *          snapshot처럼 이미 rate-gated된 경로에서만 호출한다.
 */
float pll_get_theta_e_rad(const pll_t *self);

/**
 * @brief 가장 최근 PLL output의 읽기 전용 주소를 반환한다.
 *
 * @param[in] self pll_update_fast()를 완료한 PLL instance.
 * @return @p self가 소유하는 최신 추정 결과의 읽기 전용 주소.
 *
 * @pre @p self는 NULL이 아니고 초기화되어야 한다.
 * @note 반환 포인터는 다음 update 전까지만 사용한다.
 * @note Header의 `static inline`이다 — LTO 없이도 호출부(App 등 다른 TU)에서 인라인되도록
 *       하기 위함이다(단순 `return &self->output;`을 함수 호출로 남기지 않는다).
 */
static inline const pll_output_t *pll_get_latest_output_fast(const pll_t *self)
{
    return &self->output;
}

/**
 * @brief Lock detector를 설정하고 unlock 상태로 초기화한다.
 *
 * @param[out] self 초기화할 detector instance.
 * @param[in] config Lock/unlock threshold, dwell, 호출 주기.
 *
 * @post 성공하면 `is_locked = false`, `phase_error_abs_filtered = 1`이다.
 *
 * @retval PLL_STATUS_OK 초기화 완료.
 * @retval PLL_STATUS_INVALID_ARGUMENT self 또는 config가 NULL임.
 * @retval PLL_STATUS_INVALID_CONFIG pll_lock_config_t의 순서/범위 조건을 만족하지 않음.
 */
pll_status_t pll_lock_detector_init(
    pll_lock_detector_t *self,
    const pll_lock_config_t *config
);

/**
 * @brief Configuration을 유지하면서 detector를 unlock 상태로 되돌린다.
 *
 * @param[in,out] self 초기화된 detector instance.
 *
 * @retval PLL_STATUS_OK Reset 완료.
 * @retval PLL_STATUS_INVALID_ARGUMENT self가 NULL임.
 * @retval PLL_STATUS_INVALID_STATE self가 초기화되지 않음.
 */
pll_status_t pll_lock_detector_reset(pll_lock_detector_t *self);

/**
 * @brief PLL의 최신 output으로 lock 판정을 한 주기 갱신한다.
 *
 * @param[in,out] self 초기화된 detector instance.
 * @param[in] pll 판정 대상 PLL. 다른 context(ADC ISR)가 갱신 중이어도 된다.
 *
 * @pre 실제 호출 간격은 config의 `update_period_s`와 일치해야 한다.
 * @note PLL `update_count`가 직전 호출과 같으면 PLL 정지로 보고 즉시 unlock하고 filtered phase
 *       error를 1로 둔다. Detector는 PLL state를 변경하지 않는다.
 * @note HAL을 호출하지 않으며 1 kHz scheduler context에서 호출하도록 설계했다.
 *
 * @return 갱신 뒤 lock 여부. self 또는 pll이 NULL이거나 초기화되지 않았으면 false.
 */
bool pll_lock_detector_update(pll_lock_detector_t *self, const pll_t *pll);

/**
 * @brief 재-seed monitor를 설정하고 불일치 counter를 0으로 초기화한다.
 *
 * @param[out] self 초기화할 monitor instance.
 * @param[in] config 기준 속도 하한, 허용 오차 비율, dwell, 호출 주기.
 *
 * @retval PLL_STATUS_OK 초기화 완료.
 * @retval PLL_STATUS_INVALID_ARGUMENT self 또는 config가 NULL임.
 * @retval PLL_STATUS_INVALID_CONFIG 범위 조건을 만족하지 않음.
 */
pll_status_t pll_reseed_monitor_init(
    pll_reseed_monitor_t *self,
    const pll_reseed_config_t *config
);

/**
 * @brief 불일치 counter를 0으로 되돌린다. Configuration과 request_count는 유지한다.
 *
 * @param[in,out] self monitor instance. NULL이면 아무것도 하지 않는다.
 */
void pll_reseed_monitor_reset(pll_reseed_monitor_t *self);

/**
 * @brief 기준 속도와 PLL 속도를 비교해 이번 주기에 재-seed가 필요한지 판정한다.
 *
 * @param[in,out] self 초기화된 monitor instance.
 * @param[in] reference_omega_e_rad_s 절대 기준(Hall) signed 전기각속도 [rad/s].
 * @param[in] has_valid_reference 기준 속도가 유효하면 true.
 * @param[in] pll_omega_e_rad_s PLL signed 추정 전기각속도 [rad/s].
 *
 * @pre 실제 호출 간격은 config의 `update_period_s`와 일치해야 한다.
 * @note 기준이 무효이거나 `min_reference_omega_e_rad_s` 미만이면 불일치로 세지 않고 counter를
 *       0으로 되돌린다. 부호가 다르거나 오차 비율이 상한을 넘는 상태가 dwell 동안 연속되면 true를
 *       한 번 반환하고 counter를 0으로 되돌린다.
 * @return 재-seed를 요청하면 true. self가 NULL이거나 초기화되지 않았으면 false.
 */
bool pll_reseed_monitor_update(
    pll_reseed_monitor_t *self,
    float reference_omega_e_rad_s,
    bool has_valid_reference,
    float pll_omega_e_rad_s
);

/** @} */

#endif /* CONTROL_PLL_H */
