/**
 * @file cycle_counter_driver.h
 * @brief 실행 시간 측정용 free-running 32비트 CPU cycle counter.
 *
 * G474의 DWT CYCCNT 대신 CPU Timer2를 SYSCLK(150 MHz)로 계속 down-count시키고, 읽을 때 뒤집어
 * 증가하는 값으로 돌려준다. 두 값의 차(`end - start`)가 경과 cycle 수다 (32비트 wrap 허용,
 * 약 28.6 s 주기).
 */

#ifndef PLATFORM_CYCLE_COUNTER_DRIVER_H
#define PLATFORM_CYCLE_COUNTER_DRIVER_H

#include <stdbool.h>
#include <stdint.h>

/**
 * @brief CPU Timer2를 prescaler 1, 최대 주기로 설정하고 시작한다.
 *
 * @return 항상 true.
 * @note CPU Timer2를 다른 용도로 쓰지 않는다. 디버거 정지 중에도 계속 센다 (free run).
 */
bool cycle_counter_driver_init(void);

/**
 * @brief 현재 cycle count를 읽는다.
 *
 * @return 증가하는 32비트 cycle count [SYSCLK cycle].
 */
uint32_t cycle_counter_driver_read(void);

#endif /* PLATFORM_CYCLE_COUNTER_DRIVER_H */
