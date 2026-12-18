/**
 * @file drive_debug_command_source.c
 * @brief debugger(CCS Expressions)용 모터별 command source를 구현한다.
 */

#include "drive_debug_command_source.h"

#include "drive_command.h"

#define DRIVE_DEBUG_COMMAND_SOURCE_MAX_ABS_SPEED_RPM (3000.0f)
#define DRIVE_DEBUG_COMMAND_SOURCE_RPM_TO_RAD_S      (0.104719758f)
#define DRIVE_DEBUG_COMMAND_SOURCE_TWO_PI            (6.283185307f)
/** Open-loop 시험 전압 상한 [V]. 전류 제어가 없으므로 작게 둔다 [C]. */
#define DRIVE_DEBUG_COMMAND_SOURCE_MAX_OPEN_LOOP_VOLTAGE_V (2.0f)

static float drive_debug_command_source_limit_speed_rpm(float speed_rpm)
{
    if (speed_rpm > DRIVE_DEBUG_COMMAND_SOURCE_MAX_ABS_SPEED_RPM) {
        return DRIVE_DEBUG_COMMAND_SOURCE_MAX_ABS_SPEED_RPM;
    }
    if (speed_rpm < -DRIVE_DEBUG_COMMAND_SOURCE_MAX_ABS_SPEED_RPM) {
        return -DRIVE_DEBUG_COMMAND_SOURCE_MAX_ABS_SPEED_RPM;
    }
    return speed_rpm;
}

void drive_debug_command_source_init(drive_debug_command_source_t *self)
{
    if (self == NULL) {
        return;
    }
    *self = (drive_debug_command_source_t) {
        .requested_mode = DRIVE_DEBUG_COMMAND_MODE_SPEED,
        .requested_i_d_a = 0.0f,
        .requested_i_q_a = 0.0f,
        .requested_speed_rpm = 0.0f,
        .start_requested = false,
        .stop_requested = false,
        /* App이 config로 이미 허용한 초기 상태와 맞춘다. false로 바꾸면 Hall 전용으로 돌아간다. */
        .sensorless_angle_requested = true,
        .applied_sensorless_angle = true,
        .applied_i_dq_a = {0.0f, 0.0f},
        .applied_speed_rpm = 0.0f,
        .is_running = false,
        .requested_open_loop_voltage_v = 0.0f,
        .requested_open_loop_frequency_hz = 0.0f,
        .fault_clear_requested = false,
        .is_fault_clear_sent = false,
        .last_status = APP_STATUS_OK,
    };
    drive_command_router_init(&self->router);
}

static void drive_debug_command_source_execute(
    drive_debug_command_source_t *self,
    app_t *app,
    const drive_command_t *command
)
{
    self->last_status = drive_command_router_execute(&self->router, app, command);
}

/**
 * @brief FAULTED에서 fault clear 요청을 두 단계로 처리한다.
 *
 * Fault manager가 아직 latch 상태면 REQUEST_FAULT_CLEAR를 한 번 보낸다 (fast loop가 전류·전압이
 * clear 문턱 아래인지 확인하고 지운다). Latch가 풀리면 RECOVER_FAULT로 READY에 돌아간다.
 */
static void drive_debug_command_source_update_fault_clear(
    drive_debug_command_source_t *self,
    app_t *app
)
{
    if (app->drive_state != APP_DRIVE_STATE_FAULTED) {
        self->fault_clear_requested = false;
        self->is_fault_clear_sent = false;
        return;
    }
    if (!self->fault_clear_requested) {
        return;
    }

    if (fault_manager_is_faulted(app->config.fault_manager)) {
        if (!self->is_fault_clear_sent) {
            const drive_command_t command = {
                .type = DRIVE_COMMAND_REQUEST_FAULT_CLEAR,
            };

            drive_debug_command_source_execute(self, app, &command);
            self->is_fault_clear_sent = (self->last_status == APP_STATUS_OK);
            if (!self->is_fault_clear_sent) {
                self->fault_clear_requested = false;
            }
        }
    } else {
        const drive_command_t command = {
            .type = DRIVE_COMMAND_RECOVER_FAULT,
        };

        drive_debug_command_source_execute(self, app, &command);
        self->fault_clear_requested = false;
        self->is_fault_clear_sent = false;
    }
}

static float drive_debug_command_source_limit_open_loop_voltage_v(float voltage_v)
{
    if (!(voltage_v > 0.0f)) {
        return 0.0f;
    }
    if (voltage_v > DRIVE_DEBUG_COMMAND_SOURCE_MAX_OPEN_LOOP_VOLTAGE_V) {
        return DRIVE_DEBUG_COMMAND_SOURCE_MAX_OPEN_LOOP_VOLTAGE_V;
    }
    return voltage_v;
}

void drive_debug_command_source_update(
    drive_debug_command_source_t *self,
    app_t *app
)
{
    app_drive_state_t drive_state;
    float requested_speed_rpm;

    if ((self == NULL) || (app == NULL)) {
        return;
    }

    drive_debug_command_source_update_fault_clear(self, app);

    drive_state = app->drive_state;
    if ((drive_state != APP_DRIVE_STATE_CURRENT_RUNNING) &&
        (drive_state != APP_DRIVE_STATE_SPEED_RUNNING) &&
        (drive_state != APP_DRIVE_STATE_RAMP_TO_ZERO) &&
        (drive_state != APP_DRIVE_STATE_OPEN_LOOP_RUNNING)) {
        self->stop_requested = false;
    }
    requested_speed_rpm = drive_debug_command_source_limit_speed_rpm(
        self->requested_speed_rpm
    );

    if ((drive_state == APP_DRIVE_STATE_READY) &&
        self->start_requested) {
        drive_command_t command;

        if (self->requested_mode == DRIVE_DEBUG_COMMAND_MODE_OPEN_LOOP) {
            const app_open_loop_command_t open_loop_command = {
                .voltage_magnitude =
                    drive_debug_command_source_limit_open_loop_voltage_v(
                        self->requested_open_loop_voltage_v
                    ),
                .omega_e_rad_s = DRIVE_DEBUG_COMMAND_SOURCE_TWO_PI *
                    self->requested_open_loop_frequency_hz,
            };

            self->last_status = app_drive_start_open_loop(app, &open_loop_command);
            self->start_requested = false;
            self->stop_requested = false;
            return;
        }
        if (self->requested_mode ==
            DRIVE_DEBUG_COMMAND_MODE_CURRENT) {
            command = (drive_command_t) {
                .type = DRIVE_COMMAND_START_CURRENT,
                .i_dq_ref = {
                    self->requested_i_d_a,
                    self->requested_i_q_a,
                },
            };
        } else {
            command = (drive_command_t) {
                .type = DRIVE_COMMAND_START_SPEED,
                .omega_m_ref_rad_s =
                    requested_speed_rpm * DRIVE_DEBUG_COMMAND_SOURCE_RPM_TO_RAD_S,
            };
        }

        self->last_status =
            drive_command_router_execute(
                &self->router,
                app,
                &command
            );
        if (self->last_status == APP_STATUS_OK) {
            if (command.type == DRIVE_COMMAND_START_CURRENT) {
                self->applied_i_dq_a = command.i_dq_ref;
            } else {
                self->applied_speed_rpm = requested_speed_rpm;
            }
        }
        self->start_requested = false;
        self->stop_requested = false;
    } else if (drive_state == APP_DRIVE_STATE_CURRENT_RUNNING) {
        if (self->stop_requested) {
            const drive_command_t command = {
                .type = DRIVE_COMMAND_STOP,
            };

            self->last_status =
                drive_command_router_execute(
                    &self->router,
                    app,
                    &command
                );
            if (self->last_status == APP_STATUS_OK) {
                self->applied_i_dq_a = (dq_t){0.0f, 0.0f};
            }
            self->requested_i_d_a = 0.0f;
            self->requested_i_q_a = 0.0f;
            self->stop_requested = false;
        } else if ((self->requested_i_d_a !=
                    self->applied_i_dq_a.d) ||
                   (self->requested_i_q_a !=
                    self->applied_i_dq_a.q)) {
            const drive_command_t command = {
                .type = DRIVE_COMMAND_SET_CURRENT,
                .i_dq_ref = {
                    self->requested_i_d_a,
                    self->requested_i_q_a,
                },
            };

            self->last_status =
                drive_command_router_execute(
                    &self->router,
                    app,
                    &command
                );
            if (self->last_status == APP_STATUS_OK) {
                self->applied_i_dq_a = command.i_dq_ref;
            }
        }
    } else if (drive_state == APP_DRIVE_STATE_OPEN_LOOP_RUNNING) {
        if (self->stop_requested) {
            self->last_status = app_drive_stop_open_loop(app);
            self->stop_requested = false;
        }
    } else if (drive_state == APP_DRIVE_STATE_SPEED_RUNNING) {
        if (self->stop_requested) {
            const drive_command_t command = {
                .type = DRIVE_COMMAND_STOP,
                .omega_m_ref_rad_s = 0.0f,
            };

            self->last_status =
                drive_command_router_execute(
                    &self->router,
                    app,
                    &command
                );
            self->requested_speed_rpm = 0.0f;
            self->stop_requested = false;
        } else if (requested_speed_rpm !=
                   self->applied_speed_rpm) {
            const drive_command_t command = {
                .type = DRIVE_COMMAND_SET_SPEED,
                .omega_m_ref_rad_s =
                    requested_speed_rpm * DRIVE_DEBUG_COMMAND_SOURCE_RPM_TO_RAD_S,
            };

            self->last_status =
                drive_command_router_execute(
                    &self->router,
                    app,
                    &command
                );
            if (self->last_status == APP_STATUS_OK) {
                self->applied_speed_rpm = requested_speed_rpm;
            }
        }
    }

    if (self->sensorless_angle_requested !=
        self->applied_sensorless_angle) {
        const drive_command_t command = {
            .type = DRIVE_COMMAND_SET_SENSORLESS_ANGLE,
            .is_sensorless_angle_enabled =
                self->sensorless_angle_requested,
        };

        self->last_status =
            drive_command_router_execute(
                &self->router,
                app,
                &command
            );
        if (self->last_status == APP_STATUS_OK) {
            self->applied_sensorless_angle =
                command.is_sensorless_angle_enabled;
        }
    }

    self->is_running =
        (app->drive_state == APP_DRIVE_STATE_CURRENT_RUNNING) ||
        (app->drive_state == APP_DRIVE_STATE_SPEED_RUNNING) ||
        (app->drive_state == APP_DRIVE_STATE_RAMP_TO_ZERO) ||
        (app->drive_state == APP_DRIVE_STATE_OPEN_LOOP_RUNNING);
}
