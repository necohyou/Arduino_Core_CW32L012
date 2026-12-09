/*
  LVD.h - programmable low voltage detector of the CW32L012x8.

  Monitors VDDA or PA00 against one of eight thresholds (1.8 .. 4.6 V)
  and either raises an interrupt or resets the chip when the level is
  crossed.  An optional digital filter (LSI or SYSCLK based) removes
  short dips.
*/
#pragma once

#include <Arduino.h>

class LVDClass {
public:
    /*
      thresholdV: 1.8 2.2 2.6 3.0 3.4 3.8 4.2 4.6 (snapped to nearest)
      resetOnTrip: false = interrupt, true = system reset
      filter: 0 = off, otherwise the filter time in 1/2^n of ... see setFilter
    */
    bool begin(float thresholdV, bool resetOnTrip = false);
    void end();
    bool isEnabled() const;

    void setSourceVdda()      { CW_LVD->CR0_f.SOURCE = 0u; }
    void setSourcePA00()      { CW_LVD->CR0_f.SOURCE = 1u; }

    /* 0 = no filter, 1..7 = LSI filter time 1/2 .. 4/8, 8..15 = SYSCLK */
    void setFilter(uint8_t timeCode, bool sysclk = false);

    bool below();              /* comparator output, live */
    bool filtered();           /* output of the digital filter */
    bool tripped();            /* latched INTF, cleared by reading */

    void  attach(void (*fn)(void)) { _cb = fn; }
    void  enableInterrupt(bool on);
    float threshold() const { return _vth; }

    void (*_cb)(void) = nullptr;

private:
    float _vth = 0.0f;
};

extern LVDClass LVD;
