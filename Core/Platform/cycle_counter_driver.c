/**
 * @file cycle_counter_driver.c
 * @brief CPU Timer2 기반 cycle counter 구현.
 */

#include "cycle_counter_driver.h"

#include "driverlib.h"

bool cycle_counter_driver_init(void)
{
    CPUTimer_stopTimer(CPUTIMER2_BASE);
    CPUTimer_setPreScaler(CPUTIMER2_BASE, 0U);
    CPUTimer_setPeriod(CPUTIMER2_BASE, 0xFFFFFFFFUL);
    CPUTimer_disableInterrupt(CPUTIMER2_BASE);
    CPUTimer_setEmulationMode(CPUTIMER2_BASE, CPUTIMER_EMULATIONMODE_RUNFREE);
    CPUTimer_reloadTimerCounter(CPUTIMER2_BASE);
    CPUTimer_startTimer(CPUTIMER2_BASE);
    return true;
}

uint32_t cycle_counter_driver_read(void)
{
    /* TIM register는 down-counter다. 뒤집어서 증가하는 값으로 만든다. */
    return 0xFFFFFFFFUL - CPUTimer_getTimerCount(CPUTIMER2_BASE);
}
