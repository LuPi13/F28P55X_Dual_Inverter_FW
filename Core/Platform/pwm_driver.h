/**
 * @file pwm_driver.h
 * @brief 모터 하나의 3상 ePWM 출력과 CMPSS 하드웨어 과전류 trip을 다루는 driver.
 *
 * - 상마다 ePWM 하나: up-down count, A = 상단(H), B = 하단(L), deadband AHC(Active High
 *   Complementary) [`docs/02` §1]. Duty는 G474와 같이 상단 on 비율 [0, 1]이다.
 * - 출력 차단은 trip zone one-shot(OST)으로 한다. TZA/TZB action = Low → 게이트 드라이버 두 입력이
 *   모두 Low = 두 FET off.
 *   - Software 차단: @ref pwm_driver_disable 이 OST를 강제한다. 초기화 직후 상태도 이것이다.
 *   - Hardware 차단: 이 모터의 CMPSS 두 개(V·W상 양방향) → ePWM X-BAR TRIPn → DCAEVT1 → OST
 *     [`docs/02` §3, `docs/04`]. CPU 개입 없이 즉시 끈다.
 * - 디버거 정지: TZ6(CBC6) = emulation stop을 cycle-by-cycle trip으로 걸어 정지 중 출력을 Low로
 *   둔다 [TI-EX]. ePWM counter는 free run이라 정지 중에도 ADC trigger가 계속 나온다.
 * - 상 a의 ePWM이 CTR = 0에서 ADC SOCA를 낸다. 이때 상단 FET on 구간의 가운데다.
 *
 * 초기화 순서: ePWM·trip zone·CMPSS를 모두 설정하고 OST를 강제한 뒤에 GPIO mux를 ePWM으로
 * 바꾼다 (`docs/04` §5). 보드 10 kΩ pull-down이 그 전까지 게이트 입력을 Low로 잡는다.
 */

#ifndef PLATFORM_PWM_DRIVER_H
#define PLATFORM_PWM_DRIVER_H

#include <stdbool.h>
#include <stdint.h>

#include "vector_types.h"

/**
 * @brief PWM driver 상태 code.
 */
typedef enum {
    PWM_DRIVER_STATUS_OK = 0,              /**< 요청한 동작을 정상적으로 완료함. */
    PWM_DRIVER_STATUS_INVALID_ARGUMENT,    /**< NULL 인자 또는 초기화되지 않은 instance. */
    PWM_DRIVER_STATUS_INVALID_TIMER,       /**< 주파수·deadband·위상 설정이 범위를 벗어남. */
    PWM_DRIVER_STATUS_INVALID_COMPARE_UNIT, /**< G474 호환. 쓰지 않는다. */
    PWM_DRIVER_STATUS_HARDWARE_TRIP_ACTIVE, /**< CMPSS trip이 latch되어 있거나 비교기가 아직 넘어 있음. */
} pwm_driver_status_t;

/**
 * @brief 상 하나의 ePWM과 핀.
 */
typedef struct {
    uint32_t epwm_base;       /**< `EPWM1_BASE` 등. */
    uint32_t gpio_high;       /**< 상단(A) GPIO 번호. */
    uint32_t gpio_low;        /**< 하단(B) GPIO 번호. */
    uint32_t pin_config_high; /**< 상단 pin mux 값 (`GPIO_0_EPWM1_A` 등). */
    uint32_t pin_config_low;  /**< 하단 pin mux 값. */
} pwm_driver_phase_config_t;

/**
 * @brief CMPSS 하나(상 하나의 양방향 과전류)와 X-BAR 연결.
 */
typedef struct {
    uint32_t cmpss_base;      /**< `CMPSS3_BASE` 등. */
    uint16_t hp_mux_select;   /**< `ASysCtl_CMPHPMuxSelect` (`ASYSCTL_CMPHPMUX_SELECT_3` 등). */
    uint16_t lp_mux_select;   /**< `ASysCtl_CMPLPMuxSelect`. */
    uint16_t input_mux_value; /**< 입력 핀 mux 번호 (`docs/02` §3 표). */
    uint32_t xbar_mux_config; /**< `XBAR_EPWMMuxConfig` (`XBAR_EPWM_MUX04_CMPSS3_CTRIPH_OR_L` 등). */
    uint32_t xbar_mux_mask;   /**< 같은 mux의 enable mask (`XBAR_MUX04` 등). */
} pwm_driver_comparator_config_t;

/**
 * @brief 모터 하나의 PWM 설정.
 */
typedef struct {
    pwm_driver_phase_config_t phase_a; /**< 논리적 a상(U). 이 ePWM이 ADC SOCA를 낸다. */
    pwm_driver_phase_config_t phase_b; /**< 논리적 b상(V). */
    pwm_driver_phase_config_t phase_c; /**< 논리적 c상(W). */
    pwm_driver_comparator_config_t comparator[2]; /**< 감시하는 두 상(V, W)의 CMPSS. */
    uint16_t xbar_trip;        /**< `XBAR_TripNum` (모터마다 다르게: M1 TRIP4, M2 TRIP5). */
    uint16_t dc_trip_input;    /**< 같은 trip의 `EPWM_DigitalCompareTripInput`. */
    float tbclk_hz;            /**< ePWM time-base clock [Hz]. */
    float pwm_frequency_hz;    /**< Carrier 주파수 [Hz]. */
    float dead_time_s;         /**< 상승·하강 deadband [s]. */
    bool is_sync_source;       /**< true면 phase_a의 ePWM이 sync 원점(EPWM1)이다. */
    float carrier_phase_deg;   /**< Sync 원점 대비 carrier 위상 [deg], [0, 360). sync 원점 모터는 0. */
    float overcurrent_trip_a;  /**< CMPSS 양방향 trip 전류 [A]. */
    float current_gain_a_per_count; /**< ADC/DAC code 하나당 전류 [A/count]. */
    float current_zero_counts; /**< 0 A의 DAC code [count]. */
} pwm_driver_config_t;

/**
 * @brief 모터 하나의 PWM driver instance.
 */
typedef struct {
    pwm_driver_config_t config; /**< 초기화 시 복사한 설정. */
    uint32_t epwm_base[3];      /**< a/b/c상 ePWM base. */
    uint16_t period_counts;     /**< TBPRD [count]. Duty 1 = CMPA TBPRD. */
    uint16_t dac_high_counts;   /**< CMPSS 상한 DAC code. */
    uint16_t dac_low_counts;    /**< CMPSS 하한 DAC code. */
    volatile uint32_t hardware_trip_count; /**< 감지된 hardware trip 횟수 (진단). */
    bool is_initialized;  /**< pwm_driver_init() 정상 완료 여부. */
    volatile bool is_enabled; /**< 마지막 enable/disable로 기록한 논리적 출력 상태. */
    bool was_hardware_trip_active; /**< 직전 조회의 hardware trip 상태 (횟수 계산용). */
} pwm_driver_t;

/**
 * @brief 모든 ePWM의 time-base clock(TBCLKSYNC)을 멈춘다.
 *
 * @note 모터별 pwm_driver_init() 전에 부른다. 이후 pwm_driver_start_time_base()로 한꺼번에
 *       시작해야 sync가 맞는다.
 */
void pwm_driver_stop_time_base(void);

/**
 * @brief 모든 ePWM의 time-base clock을 동시에 시작한다.
 */
void pwm_driver_start_time_base(void);

/**
 * @brief ePWM 세 개, trip zone, CMPSS 두 개, X-BAR를 설정하고 출력을 OST로 끈 채 GPIO를 ePWM에 연결한다.
 *
 * @param self 초기화할 instance.
 * @param config 설정.
 * @return 상태 code.
 * @post 출력은 꺼져 있다 (is_enabled = false). Duty는 50 %.
 */
pwm_driver_status_t pwm_driver_init(
    pwm_driver_t *self,
    const pwm_driver_config_t *config
);

/**
 * @brief OST를 풀어 출력을 켠다.
 *
 * @param self 초기화된 instance.
 * @retval PWM_DRIVER_STATUS_OK 출력을 켬.
 * @retval PWM_DRIVER_STATUS_HARDWARE_TRIP_ACTIVE Hardware trip latch가 남아 있어 켜지 않음.
 */
pwm_driver_status_t pwm_driver_enable(
    pwm_driver_t *self
);

/**
 * @brief OST를 강제해 출력을 끈다. ISR과 main loop 어디서 불러도 된다.
 *
 * @param self 초기화된 instance.
 * @return 상태 code.
 */
pwm_driver_status_t pwm_driver_disable(
    pwm_driver_t *self
);

/**
 * @brief Duty를 검증한 뒤 기록한다.
 *
 * @param self 초기화된 instance.
 * @param duty a/b/c상 상단 on 비율 [0, 1].
 * @return 상태 code.
 */
pwm_driver_status_t pwm_driver_set_duty(
    pwm_driver_t *self,
    const abc_t *duty
);

/**
 * @brief Duty를 검증 없이 기록한다 (ADC fast loop용). [0, 1] 밖은 잘라낸다.
 *
 * @param self 초기화된 instance.
 * @param duty a/b/c상 상단 on 비율.
 * @note 새 값은 다음 CTR = 0에서 적용된다 (shadow load).
 */
void pwm_driver_set_duty_fast(
    const pwm_driver_t *self,
    const abc_t *duty
);

/**
 * @brief CMPSS 과전류가 trip zone을 건 상태(latch)인지 확인한다.
 *
 * @param self 초기화된 instance.
 * @return 세 ePWM 중 하나라도 DCAEVT1 trip flag가 서 있거나, 출력을 켠 상태에서 OST가 서 있으면 true.
 *         true면 is_enabled를 false로 맞춘다 (hardware가 이미 출력을 껐다).
 * @note ADC fast loop에서 매 주기 부른다. 래치는 pwm_driver_clear_hardware_trip()으로만 지운다.
 */
bool pwm_driver_is_hardware_trip_active_fast(pwm_driver_t *self);

/**
 * @brief 출력이 꺼진 상태에서 CMPSS latch와 DCAEVT1 trip flag를 지운다. OST 출력 차단은 유지한다.
 *
 * @param self 초기화된 instance.
 * @retval PWM_DRIVER_STATUS_OK 지움.
 * @retval PWM_DRIVER_STATUS_INVALID_ARGUMENT 출력이 켜져 있음.
 * @retval PWM_DRIVER_STATUS_HARDWARE_TRIP_ACTIVE 비교기 출력이 아직 넘어 있어 지우지 않음.
 */
pwm_driver_status_t pwm_driver_clear_hardware_trip(pwm_driver_t *self);

#endif /* PLATFORM_PWM_DRIVER_H */
