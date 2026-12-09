/*
  LowPower.h - sleep / deep sleep for CW32L012x8.

  Both calls return when *any* enabled interrupt fires.  Set the wake
  source up first (attachInterrupt on a pin, RTC second tick, ...).
*/
#pragma once

#include <Arduino.h>

class LowPowerClass {
public:
    /* core clock stopped, peripherals keep running: fastest wake */
    void idle();
    /* core + most clocks off (SLEEPDEEP): lowest draw, same wake sources */
    void deepSleep();
    /* return straight to sleep when an ISR exits (no main loop re-entry) */
    void sleepOnExit(bool enable);
    /* enter low power mode right away, without returning to the caller */
    void sleepForever();
};

extern LowPowerClass LowPower;
