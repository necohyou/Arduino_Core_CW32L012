/*
  DAC.h — on-chip 12-bit DAC library for the CW32L012x8 Arduino core.

  Two channels, fixed pins (analog function):
    DAC_OUT1 = PB00
    DAC_OUT2 = PB01

  Usage:
    #include <DAC.h>
    DAC.begin(PB00);
    DAC.write(PB00, 2048);      // 0 .. 4095

  All peripheral configuration goes through the CW32L012 Standard
  Peripheral Library (SPL).
*/

#ifndef _CW32L012_DAC_H_
#define _CW32L012_DAC_H_

#include <stdint.h>
#include "Arduino.h"

#define DAC_OUT1 PB00
#define DAC_OUT2 PB01

class DACClass {
public:
    DACClass();

    /* enable the DAC channel that drives `pin` (PB00 / PB01) */
    bool begin(uint8_t pin);
    void end(uint8_t pin);

    /* right-aligned 12-bit value, 0..4095 */
    void write(uint8_t pin, uint16_t value);
    void write(uint16_t value) { write(_lastPin, value); }

    uint16_t read(uint8_t pin);
    uint16_t read(void) { return read(_lastPin); }

private:
    static int channelOf(uint8_t pin);

    bool _ch1On;
    bool _ch2On;
    uint8_t _lastPin;
};

extern DACClass DAC;

#endif /* _CW32L012_DAC_H_ */
