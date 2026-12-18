/**
 * @file c28x_compat.h
 * @brief G474에서 옮겨 온 hardware-independent 코드를 C28x 컴파일러로 빌드하기 위한 호환 정의.
 *
 * 이 header는 컴파일 옵션 `--preinclude`로 모든 C 파일 앞에 들어간다 (`.cproject`).
 * 옮겨 온 Algorithm/Control/App 코드를 G474 원본과 같은 모양으로 유지해 두 저장소 사이의
 * 비교·동기화를 쉽게 하려는 목적이다.
 *
 * - C28x의 최소 주소 단위는 16비트라서 C2000 CGT `<stdint.h>`는 `uint8_t`/`int8_t`를 정의하지
 *   않는다. driverlib `inc/hw_types.h`와 같은 방식(16비트 type의 별칭)으로 정의한다.
 *   값의 범위는 16비트이므로 255를 넘는 wrap에 기대는 코드를 쓰지 않는다.
 * - G474의 CMSIS `__DMB()`는 compiler barrier인 c28x_compiler_barrier()로 바꾼다. C28x는
 *   단일 코어이고 store가 프로그램 순서대로 완료되므로 hardware barrier는 필요 없고, optimizer가
 *   double buffer 기록과 volatile index publish의 순서를 바꾸지 못하게만 하면 된다.
 */

#ifndef COMMON_C28X_COMPAT_H
#define COMMON_C28X_COMPAT_H

#include <stdint.h>

#if defined(__TMS320C28XX__)

#if __has_include("inc/hw_types.h")
/* driverlib가 include path에 있으면 그 정의(uint8_t = uint16_t)를 그대로 쓴다. 같은 typedef를
 * 두 번 선언해 생기는 경고(#303)를 피한다. */
#include "inc/hw_types.h"
#else
/* driverlib inc/hw_types.h와 같은 정의. */
typedef uint16_t uint8_t;
typedef int16_t int8_t;
#endif

#ifndef UINT8_MAX
#define UINT8_MAX (0xFFU)
#endif
#ifndef INT8_MAX
#define INT8_MAX  (0x7F)
#endif
#ifndef INT8_MIN
#define INT8_MIN  (-INT8_MAX - 1)
#endif

/**
 * @brief Optimizer가 이 호출을 가로질러 memory access 순서를 바꾸지 못하게 하는 compiler barrier.
 *
 * 다른 번역 단위에 정의한 non-inline 함수 호출이라 compiler는 이 함수가 모든 memory를 읽고
 * 쓴다고 가정한다. 링크 시점 최적화(`--program_level_compile`)를 켜면 이 가정이 깨질 수 있으므로
 * 켜지 않는다.
 */
void c28x_compiler_barrier(void);

#define __DMB() c28x_compiler_barrier()

#endif /* __TMS320C28XX__ */

#endif /* COMMON_C28X_COMPAT_H */
