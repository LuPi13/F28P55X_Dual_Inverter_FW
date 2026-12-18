/**
 * @file cordic_driver.h
 * @brief 삼각함수 계산 driver. G474의 CORDIC driver와 같은 API를 C28x TMU로 구현한다.
 *
 * App은 G474와 같은 이름으로 호출한다. F28P55x에는 CORDIC peripheral이 없고, 대신 CPU의
 * TMU(Trigonometric Math Unit) 명령 `SINPUF32`/`COSPUF32`를 쓴다. TMU 명령은 CPU 명령이라
 * peripheral 공유·초기화 문제가 없고 ISR과 main loop에서 동시에 써도 된다.
 */

#ifndef PLATFORM_CORDIC_DRIVER_H
#define PLATFORM_CORDIC_DRIVER_H

/**
 * @brief 삼각함수 driver 상태 code.
 */
typedef enum {
    CORDIC_DRIVER_STATUS_OK = 0,           /**< 요청한 초기화 또는 계산을 완료함. */
    CORDIC_DRIVER_STATUS_INVALID_ARGUMENT, /**< NULL, alias된 출력 또는 지원 범위 밖 입력. */
    CORDIC_DRIVER_STATUS_INVALID_STATE     /**< 초기화되지 않음. */
} cordic_driver_status_t;

/**
 * @brief Driver를 사용 가능 상태로 표시한다. TMU는 설정할 register가 없다.
 *
 * @retval CORDIC_DRIVER_STATUS_OK 항상.
 */
cordic_driver_status_t cordic_driver_init(void);

/**
 * @brief 각도의 sine과 cosine을 계산한다.
 *
 * @param[in] theta_rad 계산할 각도 [rad]. 유한한 [-2*pi, 2*pi] 범위를 지원한다.
 * @param[out] sin_theta sine 결과.
 * @param[out] cos_theta cosine 결과.
 * @retval CORDIC_DRIVER_STATUS_OK 계산 완료.
 * @retval CORDIC_DRIVER_STATUS_INVALID_ARGUMENT NULL/alias 출력 또는 범위 밖 각도.
 * @retval CORDIC_DRIVER_STATUS_INVALID_STATE 초기화되지 않음.
 */
cordic_driver_status_t cordic_driver_sin_cos(
    float theta_rad,
    float *sin_theta,
    float *cos_theta
);

/**
 * @brief 검증 없이 sine과 cosine을 계산한다 (ADC fast loop용).
 *
 * @param[in] theta_rad 유한한 각도 [rad]. 범위는 제한하지 않는다 (TMU 입력 전에 한 바퀴로 접는다).
 * @param[out] sin_theta sine 결과.
 * @param[out] cos_theta cosine 결과.
 */
void cordic_driver_sin_cos_fast(
    float theta_rad,
    float *sin_theta,
    float *cos_theta
);

/**
 * @brief 직교 좌표를 크기와 위상으로 바꾼다.
 *
 * @param[in] x x 성분.
 * @param[in] y y 성분.
 * @param[out] magnitude 벡터 크기.
 * @param[out] theta_rad `atan2(y, x)`에 해당하는 위상 [-pi, pi] [rad].
 * @retval CORDIC_DRIVER_STATUS_OK 계산 완료.
 * @retval CORDIC_DRIVER_STATUS_INVALID_ARGUMENT NULL/alias 출력 또는 유한하지 않은 입력.
 * @retval CORDIC_DRIVER_STATUS_INVALID_STATE 초기화되지 않음.
 */
cordic_driver_status_t cordic_driver_cartesian_to_polar(
    float x,
    float y,
    float *magnitude,
    float *theta_rad
);

#endif /* PLATFORM_CORDIC_DRIVER_H */
