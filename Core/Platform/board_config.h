/**
 * @file board_config.h
 * @brief 모터1/모터2의 하드웨어 차이(ePWM, ADC, CMPSS, 홀 GPIO)와 센서 환산을 모은 설정 표.
 *
 * 핀·채널·mux 번호의 출처는 `docs/02_pin_map.md`, 환산은 `docs/03_sensing_scaling.md`다.
 * 두 모터의 차이는 이 표에만 둔다 (`AGENTS.md` 코드 규칙).
 */

#ifndef PLATFORM_BOARD_CONFIG_H
#define PLATFORM_BOARD_CONFIG_H

#include <stdint.h>

#include "adc_driver.h"
#include "current_sensor.h"
#include "hall_driver.h"
#include "pwm_driver.h"
#include "voltage_sensor.h"

/** 모터 수. */
#define BOARD_MOTOR_COUNT           (2U)
/** 모터1 index. */
#define BOARD_MOTOR_1               (0U)
/** 모터2 index. */
#define BOARD_MOTOR_2               (1U)

/** SYSCLK = 20 MHz XTAL x 30 / 4 [Hz] (`device.h`). */
#define BOARD_SYSCLK_HZ             (150000000.0f)
/** PWM carrier = ADC fast loop 주파수 [Hz] [U-2026-11-30]. */
#define BOARD_PWM_FREQUENCY_HZ      (20000.0f)
/** 정수형 fast loop 주파수 [Hz]. */
#define BOARD_FAST_LOOP_FREQUENCY_HZ (20000UL)

/**
 * @brief 모터 하나의 Platform 설정 묶음.
 */
typedef struct {
    adc_driver_config_t adc;            /**< 전류 3상 + VDC ADC 입력. */
    pwm_driver_config_t pwm;            /**< ePWM 3개 + CMPSS 2개 trip. */
    hall_driver_config_t hall;          /**< 홀 GPIO 3개. */
    current_sensor_config_t current_sensor; /**< ACS725 환산과 offset 보정 조건. */
    voltage_sensor_config_t voltage_sensor; /**< VDC 분압 환산. */
    uint32_t debug_gpio;                /**< ISR 실행 시간 표시용 GPIO (LaunchPad LED). */
    uint32_t debug_pin_config;          /**< debug_gpio의 pin mux 값. */
} board_motor_config_t;

/** 모터별 설정 표. index는 @ref BOARD_MOTOR_1, @ref BOARD_MOTOR_2. */
extern const board_motor_config_t board_motor_config[BOARD_MOTOR_COUNT];

/**
 * @brief 모터 구동에 쓰지 않는 보드 핀을 안전한 상태로 둔다.
 *
 * - CHOP_REQ(GPIO62, 나중에 EPWM10A): 일반 입력. 보드 10 kΩ pull-down으로 초퍼 software 요청 없음.
 *   하드웨어 비교기 경로는 MCU와 무관하게 동작한다 (`docs/02` §5).
 * - CHOP_STAT(GPIO22): 일반 입력.
 * - Debug GPIO 두 개: 출력 Low.
 */
void board_init_misc_pins(void);

#endif /* PLATFORM_BOARD_CONFIG_H */
