/*
  wiring_private.h — helpers shared by the wiring_*.cpp implementation files.

Include Arduino.h before this header: it needs pin_size_t / PinMode, and
Arduino.h pulls in UARTClass.h -> PinMux.h -> this file, so including it
first would leave that chain seeing an empty (still-being-included) header.

  Every GPIO operation in the core goes through the four functions below, so
  the pin encoding and the SPL GPIO_Init boilerplate exist in one place only.
*/

#pragma once

#include "Arduino.h"
#include "cw32l012_gpio.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Pin = (port << 4) | bit, port 0..3 = GPIOA, GPIOB, GPIOC, GPIOF. */
GPIO_TypeDef *cw_gpio_port(uint8_t port);
uint16_t      cw_gpio_mask(pin_size_t pin);
int           cw_pin_valid(pin_size_t pin);

/* Arduino PinMode -> GPIO_MODE_*; returns 0 for an unknown mode. */
uint32_t      cw_pinmode_to_gpio(PinMode mode);

/* Configure one pin (GPIO_MODE_*, interrupts off).  Ignores invalid pins. */
void          cw_gpio_config(pin_size_t pin, uint32_t mode);

/* Route a pin to an alternate function; the pin must already be configured. */
void          cw_pin_set_af(pin_size_t pin, uint8_t af);

#ifdef __cplusplus
}
#endif
