/*
  wiring_analog.cpp — analogRead / analogWrite / resolution and frequency control

  analogRead
      ADC1_IN0..IN11 on A0..A11 (PA0-PA7, PB0, PB1, PB10, PB2), one-shot
      software-triggered conversion through the SPL.

  analogWrite
      PWM (default) or DAC, chosen by the "analogWrite Output" menu.

      PWM pins and the timer that drives each of them:
          PA10 -> LPTIM_OUT    (AF5)
          PB00 -> HALLTIM_OUT  (AF9)
          PB03 -> GTIM3_CH2    (AF8)

      DAC pins (menu = DAC): PB00 -> DAC_OUT1, PB01 -> DAC_OUT2, 12 bit.

      The default PWM frequency is 10 kHz and is reachable at every system
      clock the clock menu offers.  Each timer has its own set of legal clock
      dividers (GTIM: any 16-bit prescaler, LPTIM: powers of two up to 128,
      HALLTIM: /1 /2 /4 /8); for a target frequency the pair (divider,
      period) with the smallest frequency error is used, ties going to the
      larger period because that gives more duty steps.

      Pins without PWM hardware fall back to a threshold switch (HIGH above
      50 % duty), which is what Arduino sketches expect from analogWrite on
      a plain pin — otherwise Fade-style examples silently do nothing.
*/

#include "Arduino.h"
#include "wiring_private.h"
#include "cw32l012_adc.h"
#include "cw32l012_gtim.h"
#include "cw32l012_lptim.h"
#include "cw32l012_halltim.h"

#if defined(ARDUINO_ANALOGOUT_DAC)
#include "cw32l012_dac.h"
#endif

#define CW_PWM_DEFAULT_HZ  10000UL
#define CW_PWM_MAX_PERIOD  65535UL
/* ADC clock ceiling used by analogRead() (datasheet: 12 MHz at 1.8..2.8 V,
   24 MHz at 2.8..3.3 V); 3 MHz trades conversion speed for sampling time */
#ifndef CW_ADC_CLK_MAX_HZ
#define CW_ADC_CLK_MAX_HZ  3000000UL
#endif

static int           s_ad_res   = 10;                  /* bits */
static int           s_pwm_res  = 8;                   /* bits */
static unsigned long s_pwm_freq = CW_PWM_DEFAULT_HZ;   /* Hz   */

/* ------------------------------------------------------------------ */
/* PWM channel table                                                    */
/* ------------------------------------------------------------------ */
typedef enum {
    PWM_LPTIM = 1,
    PWM_HALLTIM,
    PWM_GTIM3
} pwm_kind_t;

typedef struct {
    uint8_t pin;
    uint8_t kind;   /* pwm_kind_t */
    uint8_t af;
} pwm_pin_t;

static const pwm_pin_t kPwmPins[] = {
    { PA10, PWM_LPTIM,   5u },
    { PB00, PWM_HALLTIM, 9u },
    { PB03, PWM_GTIM3,   8u },
};

enum { PWM_PIN_COUNT = (int)(sizeof(kPwmPins) / sizeof(kPwmPins[0])) };

typedef struct {
    uint8_t  ready;    /* timer + pin configured */
    uint32_t div;      /* timer clock divider actually used */
    uint32_t period;   /* period in timer ticks, <= 65535 */
} pwm_state_t;

static pwm_state_t s_pwm[PWM_PIN_COUNT];

/* Index of a PWM-capable pin in kPwmPins, or -1. */
static int pwm_find(pin_size_t pin)
{
    for (uint8_t i = 0; i < PWM_PIN_COUNT; i++) {
        if (kPwmPins[i].pin == pin) {
            return (int)i;
        }
    }
    return -1;
}

/* ------------------------------------------------------------------ */
/* Resolution / frequency settings                                      */
/* ------------------------------------------------------------------ */
void analogReadResolution(int bits)
{
    if (bits < 1)  { bits = 1; }
    if (bits > 12) { bits = 12; }
    s_ad_res = bits;
}

void analogWriteResolution(int bits)
{
    if (bits < 1)  { bits = 1; }
    if (bits > 16) { bits = 16; }
    s_pwm_res = bits;
}

void analogWriteFrequency(unsigned long freq)
{
    if (freq == 0)         { freq = 1; }
    if (freq > 1000000UL)  { freq = 1000000UL; }
    s_pwm_freq = freq;
    for (uint8_t i = 0; i < PWM_PIN_COUNT; i++) {
        s_pwm[i].ready = 0;          /* pins re-setup on their next write */
    }
}

/* Pick (divider, period) so that PCLK / divider / period ~= s_pwm_freq.
   The divider search itself lives in the clock object (ClockManager),
   which owns the PCLK value; only the prescaler family differs per timer. */
static void pwm_calc(TimerDividerSet set, uint32_t *out_div, uint32_t *out_period)
{
    TimerConfig t = cw_clock_timer_config(s_pwm_freq, set);
    *out_div    = t.prescaler;
    *out_period = t.period;
}

/* LPTIM PRS field is log2(divider): DIV1..DIV128 -> 0..7. */
static uint32_t lptim_prs_bits(uint32_t div)
{
    uint32_t v = 0;
    while (div > 1u) {
        div >>= 1;
        v++;
    }
    return v;
}

/* HALLTIM DIV field: 0 = PCLK, then a code that grows by 4 per /2 step. */
static uint32_t halltim_div_bits(uint32_t div)
{
    switch (div) {
        case 2: return 4u;
        case 4: return 8u;
        case 8: return 12u;
        default: return 0u;
    }
}

/* Configure pin + timer for one PWM channel (first write to that pin only). */
static void pwm_setup(uint8_t idx)
{
    const pwm_pin_t *p  = &kPwmPins[idx];
    pwm_state_t     *st = &s_pwm[idx];

    cw_gpio_config(p->pin, GPIO_MODE_OUTPUT_PP);
    cw_pin_set_af(p->pin, p->af);

    switch (p->kind) {
        case PWM_LPTIM: {
            LPTIM_TypeDef *l = CW_LPTIM;
            cw_clock_periph_enable(CW_PERIPH_LPTIM);
            pwm_calc(CW_TIMER_DIV_POW2, &st->div, &st->period);
            l->CFGR_f.PRS = lptim_prs_bits(st->div) & 0x07u;
            break;
        }

        case PWM_HALLTIM: {
            HALLTIM_TypeDef *h = CW_HALLTIM;
            cw_clock_periph_enable(CW_PERIPH_HALLTIM);
            pwm_calc(CW_TIMER_DIV_HALL, &st->div, &st->period);
            /* filter off, clock divider, TRGO = CCR match */
            h->CR = 0x0020u | halltim_div_bits(st->div);
            h->ARR = st->period - 1u;
            h->CR_f.EN = 1u;
            break;
        }

        default: {                                  /* PWM_GTIM3 */
            GTIM_TypeDef *g = CW_GTIM3;
            cw_clock_periph_enable(CW_PERIPH_GTIM3);
            pwm_calc(CW_TIMER_DIV_ANY, &st->div, &st->period);

            /* Edge-aligned up-counter, ARR preload on, no one-pulse. */
            g->CR1_f.ARPE = 1u;
            g->CR1_f.CMS  = 0u;
            g->CR1_f.DIR  = 0u;
            g->CR1_f.OPM  = 0u;
            g->CR1_f.URS  = 0u;
            g->CR1_f.UDIS = 0u;
            g->PSC = (uint16_t)(st->div - 1u);
            g->ARR = (uint16_t)(st->period - 1u);
            g->SMCR_f.SMS = 0u;

            /* OC2 = PWM mode 1, active high, preload on. */
            g->CCER_f.CC2P  = 0u;
            g->CCER_f.CC2NP = 0u;
            g->CCMR1CMP_f.CC2S  = 0u;
            g->CCMR1CMP_f.OC2FE = 0u;
            g->CCMR1CMP_f.OC2PE = 1u;
            g->CCMR1CMP_f.OC2M  = 6u;      /* PWM mode 1 */
            g->CCMR1CMP_f.OC2MH = 0u;
            g->CCER_f.CC2E = 1u;
            g->CR1_f.CEN = 1u;
            break;
        }
    }
    st->ready = 1;
}

/* Update the duty compare value of an already configured channel. */
static void pwm_write(uint8_t idx, uint32_t compare)
{
    switch (kPwmPins[idx].kind) {
        case PWM_LPTIM: {
            /* WAVPOL=POS makes the output high while CNT >= CMP (measured on
               the chip), i.e. duty = (period - cmp) / period, inverted with
               respect to Arduino.  POL_NEG gives cmp/period as high time. */
            LPTIM_TypeDef *l = CW_LPTIM;
            l->ARR = s_pwm[idx].period;
            l->CMP = compare;
            l->CFGR_f.WAVPOL = 1u;         /* LPTIM_PWM_POL_NEG */
            l->CFGR_f.WAVE   = 0u;
            l->CR0_f.EN = 1u;
            l->CR0_f.CNTSTART = 1u;        /* continuous mode */
            l->CR0_f.SNGSTART = 0u;
            break;
        }

        case PWM_HALLTIM:
            CW_HALLTIM->CCR = compare;
            break;

        default:
            CW_GTIM3->CCR2 = (uint16_t)compare;
            break;
    }
}

/* ------------------------------------------------------------------ */
/* ADC                                                                  */
/* ------------------------------------------------------------------ */
int analogRead(pin_size_t pinNumber)
{
    uint8_t  ch = digitalPinToAnalogChannel(pinNumber);
    uint16_t v  = 0;
    uint32_t guard;
    ADC_TypeDef *a = CW_ADC1;

    if (ch == 0xFFu) {
        return 0;
    }

    cw_gpio_config(pinNumber, GPIO_MODE_ANALOG);

    {   /* one-shot single-channel conversion into SQR slot 0 */
        /* ADCCLK = PCLK / 1..8; keep it <= 3 MHz so the 518-clock sampling
           time stays >= 170 us (the clock object picks the divider) */
        AdcConfig ac = cw_clock_adc_config(CW_ADC_CLK_MAX_HZ);
        cw_clock_periph_enable(CW_PERIPH_ADC);

        /* ENS = 0 (SQR0 only), single conversion, not a slave; ADCCLK divider */
        a->CR = (a->CR & ~(ADC_CR_ENS_Msk | ADC_CR_CLK_Msk |
                           ADC_CR_CONT_Msk | ADC_CR_SLAVE_Msk)) | ac.clkDiv;
        a->SQRCFR = (uint32_t)ch;              /* SQRCH0 = channel, rest 0 */
        a->SAMPLE = 0x0Fu;                     /* SQRCH0 = 518 ADCCLK cycles */
        a->CR_f.EN = 1u;                       /* enable last */
    }

    a->START = ADC_START_START_Msk;
    for (guard = 0; guard < 4800000UL; guard++) {
        if ((a->ISR & ADC_ISR_EOC_Msk) != 0u) {
            break;
        }
    }
    a->ICR = 0x0000u;                          /* all ADC flags clear this way */
    v = (uint16_t)a->RESULT0;

    if (s_ad_res < 12) {                 /* 12-bit result -> requested depth */
        v = (uint16_t)(v >> (12 - s_ad_res));
    }
    return (int)v;
}

/* ------------------------------------------------------------------ */
/* DAC output (menu "analogWrite Output = DAC")                         */
/* ------------------------------------------------------------------ */
#if defined(ARDUINO_ANALOGOUT_DAC)
static uint8_t s_dac_on[2];   /* per-channel one-shot setup cache */

static void dac_write(uint8_t pin, uint16_t v12)
{
    uint32_t ch = (pin == PB00) ? 0u : 1u;   /* 0 = channel 1, 1 = channel 2 */
    DAC_TypeDef *d = CW_DAC;

    if (!s_dac_on[ch]) {
        cw_clock_periph_enable(CW_PERIPH_DAC);
        cw_clock_periph_enable(CW_PERIPH_GPIOB);
        cw_gpio_config(pin, GPIO_MODE_ANALOG);   /* DAC out = analog pad */

        /* Channel enable must be off while its CR0 field is written. */
        if (ch == 0) {
            d->CR0_f.EN1   = 0u;
            d->CR0_f.TEN1  = 1u;      /* trigger enabled */
            d->CR0_f.TSEL1 = 0u;      /* software trigger */
            d->CR0_f.WAVE1 = 0u;      /* no noise / triangle */
            d->CR0_f.MAMP1 = 0u;
            d->CR0_f.DMAEN1 = 0u;
            d->CR0_f.EN1   = 1u;
            d->CR1_f.C1OUT = 1u;
        } else {
            d->CR0_f.EN2   = 0u;
            d->CR0_f.TEN2  = 1u;
            d->CR0_f.TSEL2 = 0u;
            d->CR0_f.WAVE2 = 0u;
            d->CR0_f.MAMP2 = 0u;
            d->CR0_f.DMAEN2 = 0u;
            d->CR0_f.EN2   = 1u;
            d->CR1_f.C2OUT = 1u;
        }
        s_dac_on[ch] = 1;
    }

    if (ch == 0) { d->DHR12R1 = v12; d->SWTRGR_f.SWTRIG1 = 1u; }
    else         { d->DHR12R2 = v12; d->SWTRGR_f.SWTRIG2 = 1u; }
}
#endif /* ARDUINO_ANALOGOUT_DAC */

/* ------------------------------------------------------------------ */
/* analogWrite                                                          */
/* ------------------------------------------------------------------ */
void analogWrite(pin_size_t pinNumber, int value)
{
    uint32_t maxduty = (1UL << s_pwm_res) - 1UL;
    uint32_t period, compare;
    int      idx;

    if (!cw_pin_valid(pinNumber)) {
        return;
    }
    if (value < 0)                { value = 0; }
    if ((uint32_t)value > maxduty) { value = (int)maxduty; }

#if defined(ARDUINO_ANALOGOUT_DAC)
    if (pinNumber == PB00 || pinNumber == PB01) {
        uint16_t v12 = (uint16_t)(((uint32_t)value * 4095UL) / maxduty);
        dac_write((uint8_t)pinNumber, v12);
        return;
    }
#endif

    idx = pwm_find(pinNumber);
    if (idx >= 0) {
        if (!s_pwm[idx].ready) {
            pwm_setup((uint8_t)idx);
        }
        period  = s_pwm[idx].period;
        compare = ((uint32_t)value * period) / (maxduty + 1UL);
        if ((uint32_t)value == maxduty) {
            compare = period;                     /* full on */
        }
        pwm_write((uint8_t)idx, compare);
        return;
    }

    pinMode(pinNumber, OUTPUT);
    digitalWrite(pinNumber, (value >= (int)((maxduty + 1UL) / 2UL)) ? HIGH : LOW);
}
