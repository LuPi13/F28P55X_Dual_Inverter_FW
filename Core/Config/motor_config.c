/**
 * @file motor_config.c
 * @brief 현재 motor의 compile-time Hall profile 정의.
 * @ingroup config_motor
 */

#include "motor_config.h"

const float motor_config_canopen_torque_reference_current_peak_a = 5.0f;

const hall_decoder_profile_t motor_config_hall_profile = {
    /* Raw Hall state 000부터 111까지의 sector mapping. */
    .sector_by_state = {
        HALL_DECODER_INVALID_SECTOR,
        5U,
        3U,
        4U,
        1U,
        0U,
        2U,
        HALL_DECODER_INVALID_SECTOR,
    },

    /*
     * Sector k 정방향 진입 edge [rad]. 1000 rpm oscilloscope 측정에서 실제 Hall 간격이
     * 60° ±1° 이내로 균일했으므로, 기존 open-loop commissioning 평균의 circular-mean offset
     * (0.583100111 rad, 약 33.41°)을 유지한 pi/3 등간격 profile을 사용한다.
     */
    .forward_edge_angle_rad = {
        0.583100111f,
        1.630297662f,
        2.677495214f,
        3.724692765f,
        4.771890316f,
        5.819087867f,
    },
};
