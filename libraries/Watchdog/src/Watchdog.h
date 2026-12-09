/*
  Watchdog.h - independent watchdog (IWDT) for CW32L012x8.

  The IWDT counts on its own ~10 kHz RC clock, independent of the system
  clock, so a stuck PLL or a dead main loop still resets the chip.
  After an IWDT reset the flag stays readable: Watchdog.causedReset().
*/
#pragma once

#include <Arduino.h>

class WatchdogClass {
public:
    /* Start the watchdog.  timeoutMs is rounded to the hardware grid
       (0.4 ms .. ~209 s); the effective value is in timeoutMs(). */
    bool begin(uint32_t timeoutMs);
    /* Keep counting through deep sleep instead of pausing. */
    bool begin(uint32_t timeoutMs, bool runInSleep);
    void feed();                      /* reload the counter */
    inline void kick() { feed(); }
    void stop();                      /* only possible before the LSI is locked */
    bool enabled();

    /* true if the last reset was caused by the watchdog (clears the flag) */
    bool causedReset();

    uint32_t timeoutMs() const { return _timeoutMs; }

private:
    uint32_t _timeoutMs;
};

extern WatchdogClass Watchdog;
