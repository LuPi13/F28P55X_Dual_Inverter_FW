/**
 * @file drive_debug_command_source.h
 * @brief debugger Live Expression용 선택형 current/speed command source를 정의한다.
 *
 * 이 module은 board bring-up에서만 사용한다. 제품 CAN/UART command source와 달리 debugger가
 * 전역 변수를 갱신하지만, 실제 lifecycle 전이는 drive_command_router_execute()로만 요청한다.
 */

#ifndef DRIVE_DEBUG_COMMAND_SOURCE_H
#define DRIVE_DEBUG_COMMAND_SOURCE_H

#include <stdbool.h>

#include "app.h"
#include "drive_command.h"

/**
 * @brief debugger command source가 시작할 drive mode.
 */
typedef enum {
    DRIVE_DEBUG_COMMAND_MODE_CURRENT = 0, /**< Current control을 시작한다. */
    DRIVE_DEBUG_COMMAND_MODE_SPEED, /**< Speed control을 시작한다. */
    DRIVE_DEBUG_COMMAND_MODE_OPEN_LOOP /**< Open-loop 전압 vector 시험을 시작한다 (bring-up). */
} drive_debug_command_mode_t;

/**
 * @brief debugger가 읽고 쓰는 drive command source 상태.
 *
 * requested_mode, requested_i_d_a, requested_i_q_a, requested_speed_rpm, start_requested,
 * stop_requested만 debugger에서 쓴다. 나머지는 관찰용 결과이며 App 또는 motor control의 canonical
 * state를 복제하지 않는다.
 */
typedef struct {
    volatile drive_debug_command_mode_t requested_mode; /**< 다음 start에 적용할 drive mode. */
    volatile float requested_i_d_a; /**< current mode의 d축 current 지령 [A]. */
    volatile float requested_i_q_a; /**< current mode의 q축 current 지령 [A]. */
    volatile float requested_speed_rpm; /**< 다음 start 또는 실행 중 SET_SPEED의 요청 속도 [rpm]. */
    volatile bool start_requested; /**< true이면 READY에서 선택한 mode의 시작을 한 번 요청한다. */
    volatile bool stop_requested; /**< true이면 실행 중인 mode의 정상 정지를 한 번 요청한다. */
    volatile bool sensorless_angle_requested; /**< true이면 sensorless FOC angle 사용을 허용한다.
        기본 true(App 초기값과 같음). 바뀔 때마다 SET_SENSORLESS_ANGLE command를 보낸다. */
    volatile bool applied_sensorless_angle; /**< 마지막으로 수락된 sensorless angle 허용 여부. */
    volatile dq_t applied_i_dq_a; /**< 마지막으로 수락된 d/q current target [A]. */
    volatile float applied_speed_rpm; /**< 마지막으로 수락된 speed target [rpm]. */
    volatile bool is_running; /**< App이 current/speed drive 상태이면 true. */
    volatile float requested_open_loop_voltage_v; /**< Open-loop 시험 전압 크기 [V]. 0이면 50 % duty
        시험. 시작할 때만 읽고 2 V로 제한한다. */
    volatile float requested_open_loop_frequency_hz; /**< Open-loop 시험 전기 주파수 [Hz]. */
    volatile bool fault_clear_requested; /**< true면 FAULTED에서 fault clear 후 READY 복귀를 요청한다.
        처리가 끝나면 false로 돌아간다. */
    bool is_fault_clear_sent; /**< REQUEST_FAULT_CLEAR를 이미 보냈으면 true. */
    volatile app_status_t last_status; /**< 마지막 command 처리 결과. */
    drive_command_router_t router; /**< 이 source 전용 command router. */
} drive_debug_command_source_t;

/**
 * @brief debugger가 접근할 board bring-up command source instance.
 */
/**
 * @brief Command source를 기본값(speed mode, 지령 0, sensorless 허용)으로 초기화한다.
 *
 * @param self 초기화할 source. 모터마다 하나씩 둔다.
 */
void drive_debug_command_source_init(drive_debug_command_source_t *self);

/**
 * @brief Debugger가 쓴 요청을 App command로 바꿔 실행한다.
 *
 * @param self 모터의 command source.
 * @param app 같은 모터의 App instance.
 * @note main loop(thread context)에서만 호출한다.
 */
void drive_debug_command_source_update(
    drive_debug_command_source_t *self,
    app_t *app
);

#endif /* DRIVE_DEBUG_COMMAND_SOURCE_H */
