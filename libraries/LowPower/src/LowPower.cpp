#include "LowPower.h"

LowPowerClass LowPower;

void LowPowerClass::idle() {
    SCB->SCR &= ~SCB_SCR_SLEEPDEEP_Msk;
    __DSB();
    __WFI();
}

void LowPowerClass::deepSleep() {
    SCB->SCR |= SCB_SCR_SLEEPDEEP_Msk;
    __DSB();
    __WFI();
}

void LowPowerClass::sleepOnExit(bool enable) {
    if (enable) SCB->SCR |= SCB_SCR_SLEEPONEXIT_Msk;
    else        SCB->SCR &= ~SCB_SCR_SLEEPONEXIT_Msk;
}

void LowPowerClass::sleepForever() {
    sleepOnExit(false);
    while (true) deepSleep();
}
