/*
  VC.h - the analog voltage comparators (VC1..VC4) of the CW32L012x8.

  Each comparator has its own input multiplexer (INP / INN, 2 bits each),
  optional hysteresis, optional window mode and an interrupt on the
  filtered output.  Source numbers map to the pin table in the datasheet.
  VC1/VC3 share one interrupt vector, VC2/VC4 the other.
*/
#pragma once

#include <Arduino.h>

class VCClass {
public:
    enum Index { VC1 = 0, VC2 = 1, VC3 = 2, VC4 = 3 };

    void begin(Index which, uint8_t inP, uint8_t inN, bool hysteresis = false);
    void end(Index which);

    bool output(Index which);          /* live comparator state */
    bool tripped(Index which);         /* INTF, cleared by the call */

    void attach(Index which, void (*fn)(void)) { _cb[which] = fn; }
    void enableInterrupt(Index which, bool on);

    /* shared 1.2 V style reference divider, DIV 0..7 */
    void refEnable(uint8_t div, bool fromVin = false);

    void (*_cb[4])(void) = { nullptr, nullptr, nullptr, nullptr };

private:
    VC_TypeDef *reg(Index which);
};

extern VCClass VC;

extern "C" void VC13_IRQHandler(void);
extern "C" void VC24_IRQHandler(void);
