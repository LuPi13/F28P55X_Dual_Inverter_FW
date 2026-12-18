/**
 * @file hall_driver.h
 * @brief 홀 센서 3선을 ADC fast loop에서 GPIO로 sampling해 상태·edge 속도를 만드는 driver.
 *
 * G474는 TIM2 XOR input capture로 edge 시각을 잡았다. F28P55x는 eCAP이 2개뿐이라
 * (`docs/02` §4) 홀 6선을 모두 capture할 수 없다. 그래서 `docs/90` Q3의 (a)안 [C]대로
 * 모터별 ADC ISR(20 kHz)에서 세 GPIO를 읽고, 상태가 바뀐 sample 사이의 sample 수로 edge 간격을
 * 잰다. 간격 분해능은 sampling 주기(50 µs)다. 출력 형식(@ref hall_signal_t)과 timeout 의미는
 * G474 driver와 같다.
 *
 * - 입력 GPIO는 6-sample qualification으로 짧은 glitch를 거른다 (@ref hall_driver_init).
 * - @ref hall_driver_sample_fast 는 같은 모터의 ADC ISR에서 App fast loop보다 먼저 부른다.
 */

#ifndef PLATFORM_HALL_DRIVER_H
#define PLATFORM_HALL_DRIVER_H

#include <stdbool.h>
#include <stdint.h>

#include "hall_signal.h"

/**
 * @brief Hall driver 상태 code.
 */
typedef enum {
    HALL_DRIVER_STATUS_OK = 0, /**< 요청한 처리를 정상적으로 완료함. */
    HALL_DRIVER_STATUS_INVALID_ARGUMENT, /**< NULL 인자. */
    HALL_DRIVER_STATUS_INVALID_CONFIG, /**< GPIO 번호·주파수·timeout 설정 오류. */
    HALL_DRIVER_STATUS_INVALID_STATE, /**< 실행 상태가 요청과 맞지 않음. */
    HALL_DRIVER_STATUS_INVALID_CAPTURE, /**< 같은 상태 재검출 등 capture integrity 오류. */
    HALL_DRIVER_STATUS_HAL_ERROR /**< G474 호환용. 이 구현에서는 쓰지 않는다. */
} hall_driver_status_t;

/**
 * @brief 모터 하나의 홀 입력 설정.
 */
typedef struct {
    uint32_t gpio_hall_a; /**< 홀 U GPIO 번호. Raw state bit 2. */
    uint32_t gpio_hall_b; /**< 홀 V GPIO 번호. Raw state bit 1. */
    uint32_t gpio_hall_c; /**< 홀 W GPIO 번호. Raw state bit 0. */
    uint32_t pin_config_hall_a; /**< 홀 U의 `GPIO_n_GPIOn` pin mux 값 (`pin_map.h`). */
    uint32_t pin_config_hall_b; /**< 홀 V의 pin mux 값. */
    uint32_t pin_config_hall_c; /**< 홀 W의 pin mux 값. */
    float sample_frequency_hz; /**< hall_driver_sample_fast() 호출 주파수 [Hz] (= ADC ISR 주파수). */
    float timeout_s; /**< 이 시간 동안 edge가 없으면 timeout [s]. G474와 같은 0.1 s를 쓴다. */
} hall_driver_config_t;

/**
 * @brief G474 driver와 같은 내부 feedback snapshot.
 */
typedef struct {
    uint8_t hall_state;       /**< A/B/C = bit 2/1/0인 raw state, 범위 [0, 7]. */
    uint32_t capture_ticks;   /**< 직전 edge 간격 [sample]. */
    float edge_rate_hz;       /**< 직전 edge interval의 역수 [Hz]. */
    uint32_t capture_count;   /**< 수락한 Hall state transition 누적 횟수. */
    uint32_t invalid_capture_count; /**< 무효 edge 누적 횟수. */
    uint32_t timeout_count;   /**< Hall edge timeout 진입 횟수. */
    bool has_state_sample;    /**< hall_state가 실제 GPIO에서 읽힌 값임. */
    bool has_valid_edge_rate; /**< edge_rate_hz를 사용할 수 있음. */
    bool is_timed_out;        /**< timeout_s 동안 edge가 없었음. */
} hall_driver_feedback_t;

/** App이 읽는 Hall signal 형식. */
typedef hall_signal_t hall_driver_signal_feedback_t;

/**
 * @brief 모터 하나의 Hall driver instance.
 */
typedef struct {
    hall_driver_config_t config; /**< 초기화 시 복사한 설정. */
    uint32_t timeout_samples; /**< timeout_s를 sample 수로 바꾼 값. */
    uint32_t samples_since_edge; /**< 마지막 수락 edge 뒤 지난 sample 수. timeout_samples에서 포화. */
    volatile hall_driver_feedback_t feedback_buffer[2]; /**< 완성 snapshot 두 벌. */
    volatile uint32_t active_feedback_index; /**< Reader에 공개된 buffer index. */
    volatile uint32_t same_state_capture_count; /**< G474 호환 진단값 (이 구현에서는 증가하지 않음). */
    volatile uint32_t overcapture_count; /**< G474 호환 진단값 (이 구현에서는 증가하지 않음). */
    volatile bool has_valid_interval_reference; /**< 다음 edge 간격의 시작 edge가 있음. */
    volatile bool capture_with_pending_timeout; /**< G474 호환 field. 쓰지 않는다. */
    volatile bool is_initialized; /**< 설정 검증과 GPIO 설정 완료 여부. */
    volatile bool is_running; /**< sampling 실행 여부. */
} hall_driver_t;

/**
 * @brief 홀 GPIO를 입력(내부 pull-up 없음, 6-sample qualification)으로 설정하고 instance를 초기화한다.
 *
 * @param self 초기화할 instance.
 * @param config 입력 설정.
 * @retval HALL_DRIVER_STATUS_OK 초기화 완료.
 * @retval HALL_DRIVER_STATUS_INVALID_ARGUMENT NULL 인자.
 * @retval HALL_DRIVER_STATUS_INVALID_CONFIG 주파수 또는 timeout이 양수가 아님.
 * @note 홀 GPIO는 보드의 SN74AC17 버퍼가 push-pull로 구동하므로 내부 pull-up을 켜지 않는다
 *       (`docs/03` §3).
 */
hall_driver_status_t hall_driver_init(
    hall_driver_t *self,
    const hall_driver_config_t *config
);

/**
 * @brief 현재 GPIO 상태를 첫 sample로 publish하고 sampling을 시작한다.
 *
 * @param self 초기화된 instance.
 * @return 상태 code.
 */
hall_driver_status_t hall_driver_start(hall_driver_t *self);

/**
 * @brief Sampling을 멈춘다. 마지막 snapshot은 그대로 남는다.
 *
 * @param self 초기화된 instance.
 * @return 상태 code.
 */
hall_driver_status_t hall_driver_stop(hall_driver_t *self);

/**
 * @brief GPIO 세 개를 읽어 edge와 timeout을 갱신한다.
 *
 * @param self 실행 중인 instance. 실행 중이 아니면 아무것도 하지 않는다.
 * @note 같은 모터의 ADC ISR에서, App fast loop보다 먼저 한 번 부른다.
 */
void hall_driver_sample_fast(hall_driver_t *self);

/**
 * @brief 내부 feedback snapshot 전체를 복사한다.
 *
 * @param self 초기화된 instance.
 * @param feedback 복사 대상.
 * @return 상태 code.
 */
hall_driver_status_t hall_driver_get_feedback(
    const hall_driver_t *self,
    hall_driver_feedback_t *feedback
);

/**
 * @brief App이 쓰는 Hall signal을 복사한다.
 *
 * @param self 초기화된 instance.
 * @param feedback 복사 대상.
 * @return 상태 code.
 */
hall_driver_status_t hall_driver_get_signal_feedback(
    const hall_driver_t *self,
    hall_driver_signal_feedback_t *feedback
);

/**
 * @brief 검증 없이 Hall signal을 복사한다 (ADC fast loop용).
 *
 * @param self 초기화된 instance.
 * @param feedback 복사 대상.
 */
void hall_driver_get_signal_feedback_fast(
    const hall_driver_t *self,
    hall_driver_signal_feedback_t *feedback
);

#endif /* PLATFORM_HALL_DRIVER_H */
