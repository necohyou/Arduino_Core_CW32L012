/*
  OPA.h - the two general purpose op-amps (OPA1 / OPA2) of the CW32L012x8.

  Register level wrapper: standalone amplifier, PGA (2x .. 32x) or
  internal follower.  Which physical pin lands on a given input channel
  is fixed by the pinout table in the datasheet, so the API talks about
  channel numbers (positive 1..4, negative 1..2) rather than pin names.
*/
#pragma once

#include <Arduino.h>

class OPAClass {
public:
    enum Mode  { Standalone = 0, PGA = 2, Follower = 3 };
    enum Gain  { G2 = 0, G4 = 1, G8 = 2, G16 = 3, G32 = 4 };
    enum Index { OPA1 = 1, OPA2 = 2 };

    /* bias: 0..7 -> 1 uA .. 8 uA (higher bias = faster, more current) */
    void begin(Index which, Mode mode, Gain gain = G2, uint8_t bias = 3);
    void end(Index which);

    void enableInputP(Index which, uint8_t ch);      /* ch 1..4 */
    void enableInputN(Index which, uint8_t ch);      /* ch 1..2 */
    void clearInputs(Index which);

    bool enabled(Index which);
    uint32_t raw(Index which);

private:
    OPA_TypeDef *reg(Index which);
};

extern OPAClass OPA;
