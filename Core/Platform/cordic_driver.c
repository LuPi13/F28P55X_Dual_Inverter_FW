/**
 * @file cordic_driver.c
 * @brief C28x TMU 명령으로 구현한 삼각함수 driver.
 */

#include "cordic_driver.h"

#include <float.h>
#include <math.h>
#include <stdbool.h>
#include <stddef.h>

#define CORDIC_DRIVER_TWO_PI_RAD          (6.28318530718f)
#define CORDIC_DRIVER_INVERSE_TWO_PI_PER_RAD (0.159154943092f)

static bool cordic_driver_is_initialized;

static bool cordic_driver_float_is_finite(float value)
{
    return (value == value) && (value <= FLT_MAX) && (value >= -FLT_MAX);
}

cordic_driver_status_t cordic_driver_init(void)
{
    cordic_driver_is_initialized = true;
    return CORDIC_DRIVER_STATUS_OK;
}

void cordic_driver_sin_cos_fast(
    float theta_rad,
    float *sin_theta,
    float *cos_theta
)
{
    /* SINPUF32/COSPUF32 입력은 per-unit 각도(1 = 한 바퀴)다. FRACF32로 한 바퀴 안으로 접는다. */
    const float theta_pu = __fracf32(theta_rad * CORDIC_DRIVER_INVERSE_TWO_PI_PER_RAD);

    *sin_theta = __sinpuf32(theta_pu);
    *cos_theta = __cospuf32(theta_pu);
}

cordic_driver_status_t cordic_driver_sin_cos(
    float theta_rad,
    float *sin_theta,
    float *cos_theta
)
{
    if ((sin_theta == NULL) || (cos_theta == NULL) || (sin_theta == cos_theta) ||
        !cordic_driver_float_is_finite(theta_rad) ||
        (theta_rad < -CORDIC_DRIVER_TWO_PI_RAD) ||
        (theta_rad > CORDIC_DRIVER_TWO_PI_RAD)) {
        return CORDIC_DRIVER_STATUS_INVALID_ARGUMENT;
    }
    if (!cordic_driver_is_initialized) {
        return CORDIC_DRIVER_STATUS_INVALID_STATE;
    }

    cordic_driver_sin_cos_fast(theta_rad, sin_theta, cos_theta);
    return CORDIC_DRIVER_STATUS_OK;
}

cordic_driver_status_t cordic_driver_cartesian_to_polar(
    float x,
    float y,
    float *magnitude,
    float *theta_rad
)
{
    if ((magnitude == NULL) || (theta_rad == NULL) || (magnitude == theta_rad) ||
        !cordic_driver_float_is_finite(x) || !cordic_driver_float_is_finite(y)) {
        return CORDIC_DRIVER_STATUS_INVALID_ARGUMENT;
    }
    if (!cordic_driver_is_initialized) {
        return CORDIC_DRIVER_STATUS_INVALID_STATE;
    }

    *magnitude = sqrtf((x * x) + (y * y));
    *theta_rad = atan2f(y, x);
    return CORDIC_DRIVER_STATUS_OK;
}
