/*
  core_tick.cpp — the 1 kHz SysTick time base (uwTick), in core code instead of
  the SPL's mcu/src/cw32l012_systick.c.

  Everything here is Cortex-M0+ core register access (SysTick + NVIC), no vendor
  driver.  The global names (uwTick, uwTickFreq, InitTick, GetTick, SysTickDelay,
  SuspendTick, ResumeTick, SysTick_Handler) are kept because user sketches and
  the header cw32l012_systick.h may refer to them.
*/

#include "Arduino.h"

extern "C" {

/* milliseconds since reset; also used by clock_cal.cpp as the high word of its
   24-bit HCLK cycle counter while it free-runs SysTick at HCLK */
volatile uint32_t uwTick;
uint32_t uwTickFreq = 1u;   /* 1 kHz */
uint32_t uwTickPrio = (1UL << 2);  /* invalid priority marker, __NVIC_PRIO_BITS=2 */

/* Start SysTick as a 1 kHz interrupt source on the given HCLK. */
void InitTick(uint32_t HclkFreq)
{
    if (SysTick_Config(HclkFreq / (1000u / uwTickFreq)) != 0u) {
        return;
    }
    NVIC_SetPriority(SysTick_IRQn, (1u << 2) - 1u);  /* lowest priority */
    uwTickPrio = (1UL << 2);
}

uint32_t GetTick(void)
{
    return uwTick;
}

void SysTickDelay(uint32_t Delay)
{
    uint32_t tickstart = uwTick;
    uint32_t wait = Delay;
    if (wait < 0xFFFFFFFFu) {
        wait += uwTickFreq;
    }
    while ((uwTick - tickstart) < wait) {
    }
}

void SuspendTick(void)
{
    SysTick->CTRL &= ~SysTick_CTRL_TICKINT_Msk;
}

void ResumeTick(void)
{
    SysTick->CTRL |= SysTick_CTRL_TICKINT_Msk;
}

} /* extern "C" */

extern "C" void SysTick_Handler(void)
{
    uwTick += uwTickFreq;
}
