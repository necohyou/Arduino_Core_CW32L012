/*
  wiring_pulse.cpp — pulseIn() / pulseInLong()

  pulseIn() measures with the hardware input capture (1 MHz tick) on the three
  pins that have a capture channel:
      PA10 -> ATIM  CH3 (AF7)
      PB00 -> GTIM1 CH3 (AF6)
      PB03 -> GTIM2 CH2 (AF5)
  On every other pin it falls back to the software loop in pulseInLong().

  Both hardware paths work the same way: arm the channel for the leading
  edge, note the counter, re-arm for the trailing edge, subtract.  The 16-bit
  counter is extended to 32 bits by counting update events in software.

  Everything here is plain register access; the channel setup is the same
  sequence the SPL used, written directly into GTIM/ATIM.
*/

#include "Arduino.h"
#include "wiring_private.h"

#define CW_CAP_TICK_HZ   1000000UL
#define CW_CAP_OVF       0x10000UL

/* Prescaler that turns PCLK into a 1 MHz capture tick. */
static uint16_t cap_psc(void)
{
    uint32_t div = cw_clock_pclk_hz() / CW_CAP_TICK_HZ;

    return (uint16_t)((div ? div : 1u) - 1u);
}

/* ------------------------- GTIM input capture ------------------------- */
/* Edge code: 1 = rising, 2 = falling, 3 = both (GTIM CCxP/CCxNP pairs). */
static void gtim_ic_pol(GTIM_TypeDef *t, uint8_t ch, uint32_t pol)
{
    uint32_t p  = (pol == 1u) ? 0u : 1u;
    uint32_t np = (pol == 3u) ? 1u : 0u;

    if (ch == 2u) {
        t->CCER_f.CC2P  = p;
        t->CCER_f.CC2NP = np;
    } else {
        t->CCER_f.CC3P  = p;
        t->CCER_f.CC3NP = np;
    }
}

static void gtim_ic_init(GTIM_TypeDef *t, uint8_t ch)
{
    if (ch == 2u) {
        t->CCMR1CAP_f.CC2S   = 1u;     /* map TI2 */
        t->CCMR1CAP_f.IC2PSC = 0u;
        t->CCMR1CAP_f.IC2F   = 0u;
        t->CCER_f.CC2E = 1u;
    } else {
        t->CCMR2CAP_f.CC3S   = 1u;     /* map TI3 */
        t->CCMR2CAP_f.IC3PSC = 0u;
        t->CCMR2CAP_f.IC3F   = 0u;
        t->CCER_f.CC3E = 1u;
    }
}

/* Two-edge capture on a GTIM channel (PB00 -> GTIM1 CH3, PB03 -> GTIM2 CH2). */
static unsigned long cw_pulse_gtim(GTIM_TypeDef *tim, uint8_t channel,
                                   uint8_t state, unsigned long timeout)
{
    uint32_t pol[2], cap[2], ovf = 0;
    uint32_t it_cc = (channel == 2u) ? (1u << 2) : (1u << 3);  /* CCxIE */
    unsigned long t0;

    pol[0] = (state == HIGH) ? 1u : 2u;
    pol[1] = (state == HIGH) ? 2u : 1u;

    cw_clock_periph_enable(tim == CW_GTIM1 ? CW_PERIPH_GTIM1 : CW_PERIPH_GTIM2);

    /* Edge-aligned up-counter, ARR preload on, full 16-bit period. */
    tim->CR1_f.ARPE = 1u;
    tim->CR1_f.CMS  = 0u;
    tim->CR1_f.DIR  = 0u;
    tim->CR1_f.OPM  = 0u;
    tim->CR1_f.URS  = 0u;
    tim->CR1_f.UDIS = 0u;
    tim->PSC = cap_psc();
    tim->ARR = 0xFFFFu;
    tim->SMCR_f.SMS = 0u;

    gtim_ic_pol(tim, channel, pol[0]);
    gtim_ic_init(tim, channel);

    tim->IER |= it_cc | 0x0001u;       /* CCxIE | UIE */
    tim->CNT = 0u;
    tim->CR1_f.CEN = 1u;

    t0 = micros();
    for (uint8_t edge = 0; edge < 2u; edge++) {
        gtim_ic_pol(tim, channel, pol[edge]);
        tim->ICR = ~it_cc;             /* clear CCxIF only */

        while ((tim->ISR & it_cc) == 0u) {
            if ((tim->ISR & 0x0001u) != 0u) {
                tim->ICR = ~0x0001u;
                ovf++;
            }
            if ((micros() - t0) > timeout) {
                tim->CR1_f.CEN = 0u;
                return 0;
            }
        }
        cap[edge] = ((channel == 2u) ? tim->CCR2 : tim->CCR3) + ovf * CW_CAP_OVF;
    }

    tim->CR1_f.CEN = 0u;
    return (unsigned long)(cap[1] - cap[0]);
}

/* ------------------------- ATIM input capture ------------------------- */
/* ATIM edge code: 0 = rising, 1 = falling (CC3P / CC3NP split). */
static void atim_ic3_pol(ATIM_TypeDef *t, uint32_t pol)
{
    t->CCER_f.CC3P  = (pol == 1u) ? 1u : 0u;
    t->CCER_f.CC3NP = 0u;
}

/* Two-edge capture on PA10 / ATIM channel 3.  Returns us, 0 on timeout. */
static unsigned long cw_pulse_atim_ch3(uint8_t state, unsigned long timeout)
{
    ATIM_TypeDef *t = CW_ATIM;
    uint32_t pol[2], cap[2], ovf = 0;
    unsigned long t0;

    pol[0] = (state == HIGH) ? 0u : 1u;      /* rising / falling */
    pol[1] = (state == HIGH) ? 1u : 0u;

    cw_clock_periph_enable(CW_PERIPH_ATIM);

    /* Edge-aligned up-counter, no preload, full 16-bit period. */
    t->CR1_f.CEN  = 0u;
    t->CR1_f.DIR  = 0u;
    t->CR1_f.OPM  = 0u;
    t->CR1_f.CMS  = 0u;
    t->CR1_f.ARPE = 0u;
    t->PSC = cap_psc();
    t->ARR = 0xFFFFu;
    t->RCR = 0u;

    t->CCMR2CAP_f.CC3S   = 1u;               /* map TI3 */
    t->CCMR2CAP_f.IC3PSC = 0u;
    t->CCMR2CAP_f.IC3F   = 0u;
    atim_ic3_pol(t, pol[0]);
    t->CCER_f.CC3E = 1u;

    t->IER |= (1u << 3) | 0x0001u;           /* CC3IE | UIE */
    t->CNT = 0u;
    t->CR1_f.CEN = 1u;

    t0 = micros();
    for (uint8_t edge = 0; edge < 2u; edge++) {
        atim_ic3_pol(t, pol[edge]);
        t->ICR = ~(1u << 3);                 /* clear CC3IF only */

        while ((t->ISR & (1u << 3)) == 0u) {
            if ((t->ISR & 0x0001u) != 0u) {
                t->ICR = ~0x0001u;
                ovf++;
            }
            if ((micros() - t0) > timeout) {
                t->CR1_f.CEN = 0u;
                return 0;
            }
        }
        cap[edge] = (uint32_t)t->CCR3 + ovf * CW_CAP_OVF;
    }

    t->CR1_f.CEN = 0u;
    return (unsigned long)(cap[1] - cap[0]);
}

unsigned long pulseIn(pin_size_t pin, uint8_t state, unsigned long timeout)
{
    if (timeout == 0) {
        timeout = 1000000UL;
    }

    switch (pin) {
        case PA10:
            cw_pin_set_af(PA10, 7u);        /* ATIM_CH3 */
            return cw_pulse_atim_ch3(state, timeout);
        case PB00:
            cw_pin_set_af(PB00, 6u);        /* GTIM1_CH3 */
            return cw_pulse_gtim(CW_GTIM1, 3u, state, timeout);
        case PB03:
            cw_pin_set_af(PB03, 5u);        /* GTIM2_CH2 */
            return cw_pulse_gtim(CW_GTIM2, 2u, state, timeout);
        default:
            return pulseInLong(pin, state, timeout);
    }
}

/* Software measurement on any pin. */
unsigned long pulseInLong(pin_size_t pin, uint8_t state, unsigned long timeout)
{
    unsigned long t0, start;
    uint8_t s = (state == LOW) ? LOW : HIGH;

    t0 = micros();
    while (digitalRead(pin) == s) {              /* let a previous pulse end */
        if ((micros() - t0) > timeout) {
            return 0;
        }
    }
    while (digitalRead(pin) != s) {              /* wait for the leading edge */
        if ((micros() - t0) > timeout) {
            return 0;
        }
    }
    start = micros();
    while (digitalRead(pin) == s) {              /* measure the pulse */
        if ((micros() - t0) > timeout) {
            return 0;
        }
    }
    return micros() - start;
}
