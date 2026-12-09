/*
  wiring_tone.cpp — tone() / noTone()

  Uses GTIM4 (free timer: ATIM/GTIM1/GTIM2/GTIM3/LPTIM/HALLTIM are used for
  PWM and input capture) with its update interrupt to toggle the target pin,
  so tone() works on ANY digital pin.  GTIM4 shares IRQ 18 with GTIM3
  (GTIM34_IRQHandler).
*/

#include "Arduino.h"
#include "cw32l012_gtim.h"

static volatile uint8_t  s_tone_on    = 0;
static volatile uint8_t  s_tone_level = 0;
static pin_size_t        s_tone_pin   = 0;
static uint32_t          s_tone_end   = 0;   /* 0 = play forever */
static uint16_t          s_tone_presc = 0;   /* timer setup of the live tone */
static uint16_t          s_tone_arr   = 0;

static void tone_stop(void)
{
    CW_GTIM4->CR1_f.CEN = 0u;
    CW_GTIM4->IER &= ~0x0001u;             /* UIE */
    if (s_tone_on) {
        digitalWrite(s_tone_pin, LOW);
    }
    s_tone_on = 0;
}

void tone(uint8_t _pin, unsigned int frequency, unsigned long duration)
{
    TimerConfig c;
    uint16_t presc, arr;
    GTIM_TypeDef *g = CW_GTIM4;

    if (frequency == 0u) {
        noTone(_pin);
        return;
    }

    /* GTIM4 counts PCLK; one update interrupt per half period, so ask the
       clock object for the best (prescaler, period) at 2 * frequency. */
    c = Clock.timerConfig(2u * (uint32_t)frequency, CW_TIMER_DIV_ANY);
    presc = (uint16_t)(c.prescaler - 1u);
    arr   = (uint16_t)(c.period - 1u);

    /* Re-issuing the tone that is already playing (the toneKeyboard /
       tonePitchFollower idiom, once per loop) must not restart the timer:
       that would glitch the waveform once per call.  Only refresh the
       duration, exactly like the AVR core does. */
    if (s_tone_on && (_pin == s_tone_pin) && (presc == s_tone_presc) && (arr == s_tone_arr)) {
        s_tone_end = duration ? (uint32_t)(millis() + duration) : 0u;
        return;
    }

    Clock.enable(CW_PERIPH_GTIM4);

    /* Edge-aligned up-counter, ARR preload on, update event enabled. */
    g->CR1_f.ARPE = 1u;
    g->CR1_f.CMS  = 0u;
    g->CR1_f.DIR  = 0u;
    g->CR1_f.OPM  = 0u;
    g->CR1_f.URS  = 0u;
    g->CR1_f.UDIS = 0u;
    g->PSC = presc;
    g->ARR = arr;
    g->SMCR_f.SMS = 0u;

    s_tone_pin   = _pin;
    s_tone_level = 0;
    s_tone_end   = duration ? (uint32_t)(millis() + duration) : 0u;
    s_tone_presc = presc;
    s_tone_arr   = arr;
    s_tone_on    = 1;

    pinMode(_pin, OUTPUT);
    digitalWrite(_pin, LOW);

    g->ICR = ~0x0001u;                     /* clear UIF (write zero bits) */
    g->IER |= 0x0001u;                     /* UIE */
    NVIC_EnableIRQ(GTIM34_IRQn);
    g->CR1_f.CEN = 1u;
}

void noTone(uint8_t _pin)
{
    (void)_pin;
    tone_stop();
}

extern "C" void GTIM34_IRQHandler(void)
{
    GTIM_TypeDef *g = CW_GTIM4;

    if ((g->ISR & 0x0001u) != 0u) {        /* UIF */
        g->ICR = ~0x0001u;
        if (s_tone_on) {
            s_tone_level ^= 1u;
            digitalWrite(s_tone_pin, s_tone_level ? HIGH : LOW);
            if ((s_tone_end != 0u) && ((int32_t)(millis() - s_tone_end) >= 0)) {
                tone_stop();
            }
        }
    }
    /* GTIM3 (pulseIn on PB03) runs in polling mode: nothing to do here */
}
