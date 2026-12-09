/*
  Arduino.h — Arduino core entry header for CW32L012x8 (WHXY)
  Implements ArduinoCore-API 1.5.2 with hand-written register drivers (mcu/).
  The clock tree is owned by the single clock object
  `Clock` (ClockManager.h); everything else asks it for frequencies and
  peripheral clock gating.
*/

#pragma once

#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <math.h>

#include "api/ArduinoAPI.h"

/* CW32L012 register map (headers only, SPL sources are not compiled) */
#include "cw32l012.h"
#include "cw32l012_sysctrl.h"
#include "cw32l012_gpio.h"

/* the one clock object: frequencies, dividers, peripheral clock gating */
#include "ClockManager.h"

/* CW_CORE_VERSION: which build of this core (see VERSIONS.md at the package root) */
#include "CoreVersion.h"

#include "pins_arduino.h"

/* interrupts() / noInterrupts() must be defined by the core (Common.h) */
#define interrupts()    __enable_irq()
#define noInterrupts()  __disable_irq()

#ifdef __cplusplus
/* UARTClass.h declares Serial1/Serial2/Serial3 (+ Serial = UART3) for the
   instances switched on in the "UARTx" menus */
#include "UARTClass.h"
#if defined(ARDUINO_SERIAL_BACKEND_RTT)
/* Serial = SEGGER RTT (debug probe channel); UARTClass stays available */
#include "RTTClass.h"
#endif
#endif

/* ---------------------------------------------------------------------- */
/* board core extras (non-ArduinoAPI, provided for user convenience)       */
/* ---------------------------------------------------------------------- */
#ifdef __cplusplus
extern "C" {
#endif

/* ADC resolution control: default 10 bits (0..1023), max 12 bits. */
void analogReadResolution(int bits);
/* PWM resolution control: default 8 bits (0..255), max 16 bits. */
void analogWriteResolution(int bits);
/* Default PWM frequency for analogWrite() pins, default 10 kHz
   (reachable at every supported system clock). */
void analogWriteFrequency(unsigned long freq);
/* 32-bit integer square root on the EAU hardware unit: floor(sqrt(x)).
   The same EAU unit also transparently backs all C integer division
   (a/b, a%b) via the ARM EABI runtime hooks — no sketch change needed. */
uint32_t isqrt32(uint32_t x);

#ifdef __cplusplus
}
#endif

#ifdef __cplusplus
/* Sketch convenience: ArduinoCore-API declares digitalWrite(pin, PinStatus)
   which rejects bool/int toggling idioms like digitalWrite(p, !digitalRead(p)).
   This overload keeps common sketches compiling. */
static inline void digitalWrite(pin_size_t pin, int level)
{
    digitalWrite(pin, level ? HIGH : LOW);
}
#endif
