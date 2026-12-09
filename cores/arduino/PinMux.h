/*
  PinMux.h — one place that knows which pin may carry which peripheral signal.

  The CW32L012 routes every peripheral signal to a fixed set of pads, each
  with its own 4-bit alternate-function number (datasheet tables 5-3 .. 5-5
  plus the GPIOF pin definitions).  PinMuxTables.h holds that table,
  generated from the SPL's own AFx macros (extras/gen_pinmux.ps1), so UART,
  I2C and SPI all share one source of truth and cannot drift apart.

  Everything here is constexpr / inline: a lookup with constant arguments
  folds to a constant at compile time, the table only enters the firmware
  when something references it, and nothing is allocated at run time.

  Oscillator pins (PF00/PF01 = HSE crystal, PC14/PC15 = LSE crystal) are
  ordinary pads while the oscillator is off, so they are routed like any
  other pin.  Once an oscillator runs on them, the pad belongs to the
  oscillator and attachPin() refuses to take it.

  C interface (extern "C"):  cw_pinmux_*() below.
*/

#pragma once

#include <stdint.h>
#include "PinMuxTables.h"
#include "wiring_private.h"
#include "cw32l012.h"

namespace cw {

/* True while a crystal oscillator owns this pad (HSE on PF00/PF01, LSE on
   PC14/PC15).  The enable bits live in SYSCTRL->CR1. */
inline bool pinOwnedByOscillator(uint8_t pin)
{
    switch (pin) {
        case PF00:
        case PF01:
            return (CW_SYSCTRL->CR1 & SYSCTRL_HSEEN) != 0u;
        case PC14:
        case PC15:
            return (CW_SYSCTRL->CR1 & SYSCTRL_CR1_LSEEN_Msk) != 0u;
        default:
            return false;
    }
}

/* Route `pin` to peripheral signal `f`: GPIO mode first, then the AF
   number.  Returns false (and touches nothing) when the pad cannot carry
   that function or a running oscillator owns it. */
inline bool attachPin(uint8_t pin, PinFunction f, uint32_t gpioMode)
{
    int af = lookupAf(f, pin);

    if ((af < 0) || pinOwnedByOscillator(pin)) {
        return false;
    }
    cw_gpio_config(pin, gpioMode);
    cw_pin_set_af(pin, (uint8_t)af);
    return true;
}

/* Current 4-bit alternate-function number of a pad (0xFF when invalid). */
inline uint8_t pinAf(uint8_t pin)
{
    GPIO_TypeDef *port;

    if (!cw_pin_valid(pin)) {
        return 0xFFu;
    }
    port = cw_gpio_port(digitalPinToPort(pin));
    uint32_t afr = ((pin & 0x0Fu) < 8u) ? port->AFRL : port->AFRH;

    return (uint8_t)((afr >> (4u * (pin & 7u))) & 0xFu);
}

/* Give a pad back to plain GPIO input (alternate function 0).
 *
 * A pad that keeps the AF of a peripheral *input* (RXD, MISO, SCL, SDA)
 * keeps feeding that input after the peripheral was moved to another pad.
 * Measured on CW32L012: an I2C slave re-begun on other pads stays deaf until
 * the previous pads' AF is cleared.  end() and every pin change therefore
 * detach the old pad first — use attachPinTracked() so nothing is forgotten. */
void detachPin(uint8_t pin, PinFunction f);

/* Route `pin` to `f`, releasing the pad remembered in `cur` (init. 0xFF).
 * A pad that was handed to another peripheral meanwhile is left alone (see
 * detachPin(): it only clears a pad that still carries the AF this function
 * gave it — measured: SPI1.end() cleared PA07 right after UART2 was remapped
 * onto it).
 *
 * Out of line (PinMux.cpp) on purpose: every instance calls detachPin() for
 * each of its pads, and inlining it folded the pin lookup for the constant
 * pin function of each call site into its own copy (about 90 B per pad). */
inline bool attachPinTracked(uint8_t &cur, uint8_t pin, PinFunction f, uint32_t gpioMode)
{
    if (cur != pin) {
        detachPin(cur, f);
        cur = pin;
    }
    return attachPin(pin, f, gpioMode);
}

/* Release the pad remembered in `cur`. */
inline void detachPinTracked(uint8_t &cur, PinFunction f)
{
    detachPin(cur, f);
    cur = 0xFFu;
}

/* Validate without configuring — what setPins()/setSCK()/... call. */
constexpr bool canRoute(uint8_t pin, PinFunction f)
{
    return lookupAf(f, pin) >= 0;
}

/* Number of pads that can carry `f`, and the n-th of them. */
constexpr unsigned pinFunctionCount(PinFunction f)
{
    return pinFunctionTable(f).count;
}

constexpr int pinFunctionPin(PinFunction f, unsigned n)
{
    PinAfTable t = pinFunctionTable(f);
    return (n < t.count) ? (int)t.pins[n].pin : -1;
}

} // namespace cw

/* ------------------------------------------------------------------ */
/* C interface — the same table for C code, sketches or the SDK side.   */
/* Function codes are the cw::PinFunction values (see PinMuxTables.h). */
/* ------------------------------------------------------------------ */
#ifdef __cplusplus
extern "C" {
#endif

/* AF number for (pin, function), -1 when the pad cannot carry it. */
int  cw_pinmux_af(uint8_t function, uint8_t pin);

/* Route pin -> function.  gpio_mode is a GPIO_MODE_* value.
   Returns 1 on success, 0 when the pad cannot carry the function or a
   running oscillator (HSE/LSE) owns it. */
int  cw_pinmux_attach(uint8_t pin, uint8_t function, uint32_t gpio_mode);

/* Give a pad back to plain GPIO input (AF 0) — call it for every pad that
   is no longer routed to a peripheral input (RXD, MISO, SCL, SDA). */
void cw_pinmux_detach(uint8_t pin, uint8_t function);

/* 1 while a crystal oscillator owns the pad (PF00/PF01, PC14/PC15). */
int  cw_pinmux_osc_owned(uint8_t pin);

/* Number of pads that can carry `function`, and the n-th of them (-1). */
int  cw_pinmux_pin_count(uint8_t function);
int  cw_pinmux_pin_at(uint8_t function, uint8_t index);

#ifdef __cplusplus
}
#endif
