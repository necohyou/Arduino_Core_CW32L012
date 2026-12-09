/*
  PinMux.cpp — run-time side of PinMux.h: detachPin() and the C interface.

  The C++ helpers in PinMux.h are constexpr / inline; detachPin() lives here
  so that all instances share one copy, and this file also materialises the
  extern "C" entry points that C code (or a sketch that prefers a C API) can
  call.
*/

#include "PinMux.h"

int cw_pinmux_af(uint8_t function, uint8_t pin)
{
    return cw::lookupAf((cw::PinFunction)function, pin);
}

int cw_pinmux_attach(uint8_t pin, uint8_t function, uint32_t gpio_mode)
{
    return cw::attachPin(pin, (cw::PinFunction)function, gpio_mode) ? 1 : 0;
}

int cw_pinmux_osc_owned(uint8_t pin)
{
    return cw::pinOwnedByOscillator(pin) ? 1 : 0;
}

void cw::detachPin(uint8_t pin, cw::PinFunction f) __attribute__((noinline));
void cw::detachPin(uint8_t pin, cw::PinFunction f)
{
    int af = lookupAf(f, pin);

    /* only a pad that still carries the AF this function gave it */
    if ((af < 0) || (pinAf(pin) != (uint8_t)af)) {
        return;
    }
    cw_gpio_config(pin, GPIO_MODE_INPUT);
    cw_pin_set_af(pin, 0u);
}

void cw_pinmux_detach(uint8_t pin, uint8_t function)
{
    cw::detachPin(pin, static_cast<cw::PinFunction>(function));
}

int cw_pinmux_pin_count(uint8_t function)
{
    return (int)cw::pinFunctionCount((cw::PinFunction)function);
}

int cw_pinmux_pin_at(uint8_t function, uint8_t index)
{
    return cw::pinFunctionPin((cw::PinFunction)function, index);
}
