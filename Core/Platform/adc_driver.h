/**
 * @file adc_driver.h
 * @brief 모터 하나의 3상 전류와 DC-link 전압을 ePWM SOC로 동시에 변환하고 읽는 ADC driver.
 *
 * 한 모터의 네 신호는 서로 다른 ADC 모듈(A/B/C/D)에 있다 (`docs/02` §2). 네 모듈의 같은 SOC 번호를
 * 같은 ePWM SOCA trigger에 걸어 같은 순간에 sampling한다. 두 모터는 같은 ADC 모듈을 나눠 쓰므로
 * 모터마다 SOC 번호와 ADCINT 번호를 다르게 준다 (M1: SOC0/ADCINT1, M2: SOC1/ADCINT2) [C].
 *
 * 네 모듈 모두 그 모터의 ADCINT flag를 EOC로 세우지만 CPU 인터럽트는 @c interrupt_adc_base 하나만
 * 연다. ISR에서 @ref adc_driver_read_raw_fast 가 네 flag를 모두 확인하고 지운다.
 */

#ifndef PLATFORM_ADC_DRIVER_H
#define PLATFORM_ADC_DRIVER_H

#include <stdbool.h>
#include <stdint.h>

/**
 * @brief ADC driver 상태 code. 값의 의미는 G474 driver와 같다.
 */
typedef enum {
    ADC_DRIVER_STATUS_OK = 0,           /**< 요청한 처리를 완료함. */
    ADC_DRIVER_STATUS_INVALID_ARGUMENT, /**< 잘못된 인자. */
    ADC_DRIVER_STATUS_INVALID_CONFIG,   /**< ADC 매핑이 유효하지 않음 (같은 모듈 중복 등). */
    ADC_DRIVER_STATUS_INVALID_STATE,    /**< 초기화/실행 상태가 요청과 맞지 않음. */
    ADC_DRIVER_STATUS_NOT_READY,        /**< 네 모듈 중 아직 변환이 끝나지 않은 것이 있음. */
    ADC_DRIVER_STATUS_SYNC_ERROR,       /**< G474 호환. 이 구현에서는 쓰지 않는다. */
    ADC_DRIVER_STATUS_OVERRUN,          /**< 이전 결과를 읽기 전에 다음 변환이 끝남 (ADCINT overflow). */
    ADC_DRIVER_STATUS_INVALID_SAMPLE,   /**< 결과가 12비트 범위를 벗어남. */
} adc_driver_status_t;

/**
 * @brief 신호 하나의 ADC 입력.
 */
typedef struct {
    uint32_t adc_base;    /**< ADC 모듈 base (`ADCA_BASE` 등). */
    uint32_t result_base; /**< 같은 모듈의 result base (`ADCARESULT_BASE` 등). */
    uint16_t channel;     /**< `ADC_Channel` 값 (`ADC_CH_ADCIN2` 등). */
} adc_driver_input_config_t;

/**
 * @brief 모터 하나의 ADC 설정.
 */
typedef struct {
    adc_driver_input_config_t phase_a; /**< 논리적 a상(U) 전류. */
    adc_driver_input_config_t phase_b; /**< 논리적 b상(V) 전류. */
    adc_driver_input_config_t phase_c; /**< 논리적 c상(W) 전류. */
    adc_driver_input_config_t dc_link; /**< DC-link 전압. */
    uint16_t soc_number;       /**< 네 모듈에서 쓸 `ADC_SOCNumber`. */
    uint16_t trigger;          /**< `ADC_Trigger` (`ADC_TRIGGER_EPWM1_SOCA` 등). */
    uint16_t interrupt_number; /**< 네 모듈에서 쓸 `ADC_IntNumber`. */
    uint32_t interrupt_adc_base; /**< CPU 인터럽트를 여는 모듈 (네 입력 중 하나). */
    uint32_t sample_window_cycles; /**< S/H 창 [SYSCLK cycle], 1–512. */
} adc_driver_config_t;

/**
 * @brief 한 번의 동시 변환 결과. G474 driver와 같은 형식이다.
 */
typedef struct {
    uint16_t phase_a;    /**< a상 전류 code [count]. */
    uint16_t phase_b;    /**< b상 전류 code [count]. */
    uint16_t phase_c;    /**< c상 전류 code [count]. */
    uint16_t dc_link;    /**< DC-link 전압 code [count]. */
} adc_driver_raw_sample_t;

/**
 * @brief 모터 하나의 ADC driver instance.
 */
typedef struct {
    adc_driver_config_t config; /**< 초기화 시 복사한 설정. */
    uint32_t adc_base[4]; /**< a/b/c/dc_link 순서의 모듈 base. */
    volatile uint32_t overrun_count; /**< 감지한 ADCINT overflow 횟수. */
    volatile uint32_t not_ready_count; /**< 네 모듈 중 미완료가 있던 ISR 횟수. */
    bool is_initialized; /**< 설정 검증과 SOC 설정 완료 여부. */
    bool is_running; /**< adc_driver_start() 뒤의 실행 상태. */
    bool has_sync_error; /**< G474 호환 field. 쓰지 않는다. */
} adc_driver_t;

/**
 * @brief ADC 모듈 A–D 공통 설정: 내부 3.3 V reference, ADCCLK = SYSCLK/2, EOC pulse, 전원 켜기.
 *
 * @note 모터별 adc_driver_init() 전에 한 번 부른다. ADC를 쓰는 아날로그 핀의 analog mode도 켠다.
 */
void adc_driver_init_common(void);

/**
 * @brief 모터 하나의 SOC와 ADCINT를 설정한다.
 *
 * @param self 초기화할 instance.
 * @param config 입력 설정. 네 입력은 서로 다른 ADC 모듈이어야 한다.
 * @return 상태 code.
 * @pre adc_driver_init_common()을 먼저 불렀다. ePWM SOC trigger는 아직 켜지지 않았다.
 */
adc_driver_status_t adc_driver_init(
    adc_driver_t *self,
    const adc_driver_config_t *config
);

/**
 * @brief 남은 flag를 지우고 실행 상태로 둔다. PIE 인터럽트 enable은 호출자(main)가 한다.
 *
 * @param self 초기화된 instance.
 * @return 상태 code.
 */
adc_driver_status_t adc_driver_start(adc_driver_t *self);

/**
 * @brief 실행 상태를 끈다 (논리 상태만 바꾼다).
 *
 * @param self 초기화된 instance.
 * @return 상태 code.
 */
adc_driver_status_t adc_driver_stop(adc_driver_t *self);

/**
 * @brief 네 모듈의 완료 flag를 확인하고 결과를 읽은 뒤 flag를 지운다.
 *
 * @param self 실행 중인 instance.
 * @param sample 결과.
 * @return 상태 code.
 */
adc_driver_status_t adc_driver_read_raw(
    adc_driver_t *self,
    adc_driver_raw_sample_t *sample
);

/**
 * @brief adc_driver_read_raw()의 검증 생략판 (ADC ISR용).
 *
 * @param self 실행 중인 instance.
 * @param sample 결과. NOT_READY면 바꾸지 않는다.
 * @retval ADC_DRIVER_STATUS_OK 결과를 읽음.
 * @retval ADC_DRIVER_STATUS_NOT_READY 네 모듈 중 완료되지 않은 것이 있음 (flag는 남겨 둔다).
 * @retval ADC_DRIVER_STATUS_OVERRUN 결과를 읽었지만 이전 결과를 놓친 적이 있음.
 */
adc_driver_status_t adc_driver_read_raw_fast(
    adc_driver_t *self,
    adc_driver_raw_sample_t *sample
);

/**
 * @brief 이 모터의 ADCINT flag 네 개를 모두 지운다.
 *
 * @param self 초기화된 instance.
 * @note ISR 끝에서 App이 결과를 읽지 않은 경우에도 다음 인터럽트가 오도록 부른다.
 */
void adc_driver_clear_interrupt_fast(adc_driver_t *self);

#endif /* PLATFORM_ADC_DRIVER_H */
