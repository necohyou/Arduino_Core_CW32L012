/*
  IRMOD.h - infrared modulation block of the CW32L012x8.

  The block ANDs / ORs a data line (software bit IRSW or a UART TXD) with
  a timer carrier (GTIMx_CHy) and drives the IR output pin.  Mode numbers
  follow the combined-carrier table of the reference manual (0..15).
*/
#pragma once

#include <Arduino.h>

class IRMODClass {
public:
    /* 0: IRSW & GTIM1_CH1      1: IRSW | GTIM2_CH1
       2: GTIM1_CH1 & GTIM3_CH1 3: GTIM2_CH1 | GTIM4_CH1
       4..7: UART1_TXD with GTIM1..4, 8..11: UART2_TXD, 12..15: UART3_TXD */
    void begin(uint8_t mode, bool invert = false);
    void end();

    void data(bool level);              /* the IRSW software data bit */
    void setMode(uint8_t mode);
    void setInvert(bool invert);

    uint32_t raw() const { return CW_IRMOD->CR; }

    /* named shortcuts for the UART3 (Serial) modes */
    void uart3Carrier(uint8_t timer /* 1..4 */, bool orMode = false);
};

extern IRMODClass IRMOD;
