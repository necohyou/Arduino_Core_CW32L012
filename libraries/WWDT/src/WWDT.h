/*
  WWDT.h - window watchdog (WWDT) for CW32L012x8.

  Unlike the IWDT this one counts on PCLK and adds a window: feeding it
  before the counter has fallen below the window is itself a reset, so a
  runaway loop that hammers the feed cannot hide.
*/
#pragma once

#include <Arduino.h>

class WWDTClass {
public:
    /*
      Window off (classic watchdog).  timeoutMs is rounded to the tick grid;
      the reachable range is roughly 0.2 ms .. (64 ticks) which is ~1.4 s at
      24 MHz PCLK and ~0.35 s at 96 MHz.  Returns false when out of range.
    */
    bool begin(uint32_t timeoutMs);
    /* Window on: feed only inside the last windowMs before the timeout. */
    bool begin(uint32_t timeoutMs, uint32_t windowMs);
    void feed();
    void stop();
    /* true when the last reset came from WWDT; the flag is sticky per power
       cycle when the silicon refuses to clear it */
    bool causedReset();
    bool armed() const { return _armed; }

    uint32_t timeoutMs() const { return _timeoutMs; }
    uint32_t windowMs() const { return _windowMs; }

private:
    uint8_t _reload;
    bool _armed;
    uint32_t _timeoutMs;
    uint32_t _windowMs;
};

extern WWDTClass WWDT;
