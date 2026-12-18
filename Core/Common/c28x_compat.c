/**
 * @file c28x_compat.c
 * @brief C28x 호환 정의의 구현.
 */

#include "c28x_compat.h"

#if defined(__TMS320C28XX__)

/* 빈 함수지만 호출부에서 inline되지 않도록 별도 번역 단위에 둔다. */
void c28x_compiler_barrier(void)
{
}

#endif
