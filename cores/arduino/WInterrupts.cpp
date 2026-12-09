/*
  WInterrupts.cpp — attachInterrupt / attachInterruptParam / detachInterrupt

  Every GPIO port raises its own IRQ (GPIOA_IRQn .. GPIOF_IRQn, contiguous),
  and each port's ISR dispatches through one shared table indexed by pin.
*/

#include "Arduino.h"
#include "wiring_private.h"

extern uint8_t cw_pin_mode_cache[NUM_DIGITAL_PINS];

/* One callback slot per pin.  Plain void(void) callbacks are stored cast to
   voidFuncPtrParam and called with one ignored argument — safe on ARM EABI,
   where the extra argument simply lands in an unused register. */
typedef struct {
    voidFuncPtrParam fn;
    void            *param;
} cw_isr_t;

static cw_isr_t s_isr[NUM_DIGITAL_PINS];

static uint32_t mode_to_it(PinStatus mode)
{
    switch (mode) {
        case CHANGE:  return GPIO_IT_RISING | GPIO_IT_FALLING;
        case FALLING: return GPIO_IT_FALLING;
        case LOW:     return GPIO_IT_FALLING;
        case HIGH:
        case RISING:
        default:      return GPIO_IT_RISING;
    }
}

static void cw_attach(pin_size_t pin, PinStatus mode)
{
    GPIO_TypeDef *p;
    uint32_t      m;
    uint32_t      it;
    uint32_t      gpio_mode;

    if (!cw_pin_valid(pin)) {
        return;
    }

    gpio_mode = cw_pinmode_to_gpio((PinMode)cw_pin_mode_cache[pin]);
    if (gpio_mode == 0u) {
        gpio_mode = GPIO_MODE_INPUT;
    }

    p  = cw_gpio_port(digitalPinToPort(pin));
    m  = cw_gpio_mask(pin);
    it = mode_to_it(mode);

    /* cw_gpio_config() leaves both edge enables cleared. */
    cw_gpio_config(pin, gpio_mode);
    if ((it & GPIO_IT_RISING) == GPIO_IT_RISING) {
        p->RISEIE |= m;
    }
    if ((it & GPIO_IT_FALLING) == GPIO_IT_FALLING) {
        p->FALLIE |= m;
    }

    /* ICR clears the flags selected by the zero bits (write ~mask). */
    p->ICR = ~m;

    NVIC_EnableIRQ((IRQn_Type)(GPIOA_IRQn + digitalPinToPort(pin)));
}

void attachInterrupt(pin_size_t interruptNumber, voidFuncPtr callback, PinStatus mode)
{
    if (!cw_pin_valid(interruptNumber)) {
        return;
    }
    s_isr[interruptNumber].fn    = (voidFuncPtrParam)callback;
    s_isr[interruptNumber].param = 0;
    cw_attach(interruptNumber, mode);
}

void attachInterruptParam(pin_size_t interruptNumber, voidFuncPtrParam callback,
                          PinStatus mode, void *param)
{
    if (!cw_pin_valid(interruptNumber)) {
        return;
    }
    s_isr[interruptNumber].fn    = callback;
    s_isr[interruptNumber].param = param;
    cw_attach(interruptNumber, mode);
}

void detachInterrupt(pin_size_t interruptNumber)
{
    if (!cw_pin_valid(interruptNumber)) {
        return;
    }
    s_isr[interruptNumber].fn    = 0;
    s_isr[interruptNumber].param = 0;
    /* re-init the pin without interrupt -> SPL clears the enable bits */
    pinMode(interruptNumber, (PinMode)cw_pin_mode_cache[interruptNumber]);
}

static void cw_gpio_dispatch(GPIO_TypeDef *gpio, uint8_t port)
{
    uint32_t pend = gpio->ISR & 0xFFFFu;

    if (pend == 0u) {
        return;
    }
    gpio->ICR = ~pend;                      /* one write clears all flags */

    for (uint8_t bit = 0; bit < 16u; bit++) {
        uint32_t m = 1u << bit;
        if ((pend & m) == 0u) {
            continue;
        }
        pin_size_t pin = (pin_size_t)((port << 4) | bit);
        if (s_isr[pin].fn != 0) {
            s_isr[pin].fn(s_isr[pin].param);
        }
    }
}

/* Vector table (startup_cw32l012.S) names these unmangled. */
extern "C" {
void GPIOA_IRQHandler(void) { cw_gpio_dispatch(CW_GPIOA, 0); }
void GPIOB_IRQHandler(void) { cw_gpio_dispatch(CW_GPIOB, 1); }
void GPIOC_IRQHandler(void) { cw_gpio_dispatch(CW_GPIOC, 2); }
void GPIOF_IRQHandler(void) { cw_gpio_dispatch(CW_GPIOF, 3); }
}
