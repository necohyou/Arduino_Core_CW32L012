/*
  DAC.cpp — on-chip DAC (PB00 = OUT1, PB01 = OUT2) for the CW32L012x8
  Arduino core.  Pure register access (see cw32l012.h):

    CR0   EN1(0) DMAEN1(1) MAMP1(2:5) WAVE1(6:7) TSEL1(8:9) TEN1(10)
          EN2(16) DMAEN2(17) MAMP2(18:21) WAVE2(22:23) TSEL2(24:25) TEN2(26)
    CR1   C1OUT / C2OUT
    DHR12R1/2  data, SWTRGR  software trigger (write 1)
*/

#include "DAC.h"
#include "wiring_private.h"     /* cw_gpio_config() */

DACClass DAC;

DACClass::DACClass() : _ch1On(false), _ch2On(false), _lastPin(PB00)
{
}

int DACClass::channelOf(uint8_t pin)
{
    if (pin == PB00) {
        return 1;
    }
    if (pin == PB01) {
        return 2;
    }
    return 0;
}

bool DACClass::begin(uint8_t pin)
{
    int ch = channelOf(pin);
    DAC_TypeDef *d = CW_DAC;

    if (ch == 0) {
        return false;
    }
    if ((ch == 1 && _ch1On) || (ch == 2 && _ch2On)) {
        _lastPin = pin;
        return true;
    }

    Clock.enable(CW_PERIPH_DAC);
    Clock.enable(CW_PERIPH_GPIOB);

    /* PB00 / PB01 -> analog switch closed (no AF, just ANALOG mode) */
    cw_gpio_config(pin, GPIO_MODE_ANALOG);

    if (ch == 1) {
        d->CR0_f.EN1   = 0u;
        d->CR0_f.DMAEN1 = 0u;
        d->CR0_f.MAMP1 = 0u;
        d->CR0_f.WAVE1 = 0u;              /* no noise / triangle */
        d->CR0_f.TSEL1 = 0u;              /* software trigger */
        d->CR0_f.TEN1  = 1u;
        d->CR0_f.EN1   = 1u;
        d->CR1_f.C1OUT = 1u;
    } else {
        d->CR0_f.EN2   = 0u;
        d->CR0_f.DMAEN2 = 0u;
        d->CR0_f.MAMP2 = 0u;
        d->CR0_f.WAVE2 = 0u;
        d->CR0_f.TSEL2 = 0u;
        d->CR0_f.TEN2  = 1u;
        d->CR0_f.EN2   = 1u;
        d->CR1_f.C2OUT = 1u;
    }

    if (ch == 1) {
        _ch1On = true;
    } else {
        _ch2On = true;
    }
    _lastPin = pin;
    return true;
}

void DACClass::end(uint8_t pin)
{
    int ch = channelOf(pin);
    DAC_TypeDef *d = CW_DAC;

    if (ch == 0) {
        return;
    }
    if (ch == 1) {
        d->CR1_f.C1OUT = 0u;
        d->CR0_f.EN1   = 0u;
        _ch1On = false;
    } else {
        d->CR1_f.C2OUT = 0u;
        d->CR0_f.EN2   = 0u;
        _ch2On = false;
    }
}

void DACClass::write(uint8_t pin, uint16_t value)
{
    int ch = channelOf(pin);
    DAC_TypeDef *d = CW_DAC;

    if (ch == 0) {
        return;
    }
    /* configure the channel on first use even if the other one is already
       running (a plain `if (!_ch1On && !_ch2On)` left channel 2 uninitialised
       whenever channel 1 had been started first) */
    if (ch == 1 && !_ch1On) {
        begin(pin);
    }
    if (ch == 2 && !_ch2On) {
        begin(pin);
    }

    value &= 0x0FFFu;

    if (ch == 1) {
        d->DHR12R1 = value;
        d->SWTRGR_f.SWTRIG1 = 1u;
    } else {
        d->DHR12R2 = value;
        d->SWTRGR_f.SWTRIG2 = 1u;
    }
    _lastPin = pin;
}

uint16_t DACClass::read(uint8_t pin)
{
    int ch = channelOf(pin);
    if (ch == 0) {
        return 0;
    }
    return (uint16_t)((ch == 1) ? CW_DAC->DHR12R1 : CW_DAC->DHR12R2);
}
