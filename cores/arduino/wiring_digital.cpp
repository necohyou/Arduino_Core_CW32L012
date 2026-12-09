/*
  wiring_digital.cpp — pinMode / digitalWrite / digitalRead

  All pin setup funnels through cw_gpio_config(), so the register-level
  GPIO programming and the pin -> port/bit decoding live in exactly one
  place.  No SPL driver code is involved: the bits below are written
  straight into GPIO_TypeDef (see cw32l012.h).

    DIR      1 = input, 0 = output
    OPENDRAIN 1 = open drain (only meaningful for outputs)
    PUR      1 = pull-up on an input
    ANALOG   1 = analog function (digit input buffer off)
    RISEIE/FALLIE  edge interrupt enables
    AFRL/AFRH 4-bit alternate-function nibble per pin
*/

#include "Arduino.h"
#include "wiring_private.h"

static GPIO_TypeDef * const kPorts[4] = { CW_GPIOA, CW_GPIOB, CW_GPIOC, CW_GPIOF };

/* Last configured mode per pin, so detachInterrupt() can restore it. */
uint8_t cw_pin_mode_cache[NUM_DIGITAL_PINS];

GPIO_TypeDef *cw_gpio_port(uint8_t port)
{
    return kPorts[port & 0x03u];
}

uint16_t cw_gpio_mask(pin_size_t pin)
{
    return (uint16_t)(1u << (pin & 0x0Fu));
}

int cw_pin_valid(pin_size_t pin)
{
    return digitalPinIsValid(pin);
}

uint32_t cw_pinmode_to_gpio(PinMode mode)
{
    switch (mode) {
        case INPUT:            return GPIO_MODE_INPUT;
        case INPUT_PULLUP:     return GPIO_MODE_INPUT_PULLUP;
        /* CW32L012 has pull-ups only: the PDR register (GPIO+0x0C) discards
           every write (SWD-verified: reads back 0), so INPUT_PULLDOWN falls
           back to a floating input. */
        case INPUT_PULLDOWN:   return GPIO_MODE_INPUT;
        case OUTPUT:           return GPIO_MODE_OUTPUT_PP;
        case OUTPUT_OPENDRAIN: return GPIO_MODE_OUTPUT_OD;
        default:               return 0u;
    }
}

void cw_gpio_config(pin_size_t pin, uint32_t mode)
{
    GPIO_TypeDef *p;
    uint32_t      m;

    if (!cw_pin_valid(pin)) {
        return;
    }
    p = cw_gpio_port(digitalPinToPort(pin));
    m = cw_gpio_mask(pin);

    /* AHB clock for the port: GPIOA..GPIOC, GPIOF map to AHBEN bits 4..7. */
    CW_SYSCTRL->AHBEN |= SYSCTRL_KEY | (1u << (4u + (pin >> 4)));

    if (mode == GPIO_MODE_ANALOG) {
        p->ANALOG |= m;
        return;
    }

    p->ANALOG &= ~m;

    if ((mode & GPIO_MODE_INPUT) == GPIO_MODE_INPUT) {
        p->DIR |= m;
        p->PUR &= ~m;
        if (mode == GPIO_MODE_INPUT_PULLUP) {
            p->PUR |= m;
        }
        /* No interrupt here; attachInterrupt() sets the edge enables. */
        p->RISEIE &= ~m;
        p->FALLIE &= ~m;
    } else {
        p->DIR &= ~m;
        if (mode == GPIO_MODE_OUTPUT_PP) {
            p->OPENDRAIN &= ~m;
        } else {
            p->OPENDRAIN |= m;
        }
    }
}

void cw_pin_set_af(pin_size_t pin, uint8_t af)
{
    GPIO_TypeDef *p;
    uint32_t      shift;
    uint32_t      v;

    if (!cw_pin_valid(pin)) {
        return;
    }
    p = cw_gpio_port(digitalPinToPort(pin));
    shift = (uint32_t)(pin & 0x07u) * 4u;
    v = ((uint32_t)af & 0x0Fu) << shift;

    if ((pin & 0x08u) == 0u) {
        p->AFRL = (p->AFRL & ~(0x0Fu << shift)) | v;
    } else {
        p->AFRH = (p->AFRH & ~(0x0Fu << shift)) | v;
    }
}

void pinMode(pin_size_t pinNumber, PinMode pinMode)
{
    uint32_t mode = cw_pinmode_to_gpio(pinMode);

    if (!cw_pin_valid(pinNumber) || (mode == 0u)) {
        return;
    }
    cw_gpio_config(pinNumber, mode);
    cw_pin_mode_cache[pinNumber] = (uint8_t)pinMode;
}

void digitalWrite(pin_size_t pinNumber, PinStatus status)
{
    GPIO_TypeDef *p;

    if (!cw_pin_valid(pinNumber)) {
        return;
    }
    p = cw_gpio_port(digitalPinToPort(pinNumber));
    if (status == LOW) {
        p->BRR = cw_gpio_mask(pinNumber);
    } else {
        p->BSRR = cw_gpio_mask(pinNumber);
    }
}

PinStatus digitalRead(pin_size_t pinNumber)
{
    if (!cw_pin_valid(pinNumber)) {
        return LOW;
    }
    return ((cw_gpio_port(digitalPinToPort(pinNumber))->IDR &
             cw_gpio_mask(pinNumber)) != 0u) ? HIGH : LOW;
}
