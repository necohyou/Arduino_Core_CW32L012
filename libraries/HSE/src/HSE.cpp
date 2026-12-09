/*
  HSE.cpp — HSE oscillator control for the CW32L012x8 Arduino core.

  Thin wrapper: the oscillator itself is owned by the core's clock object
  (`Clock.enableHse()` / `Clock.disableHse()` in ClockManager.cpp), so the
  HSE frequency is known to every divider calculation in the core once the
  crystal runs.  This class only adds the convenience API.
*/

#include "HSE.h"

HSEClass HSE;

HSEClass::HSEClass() : _freq(HSE_DEFAULT_FREQ_HZ), _on(false)
{
}

bool HSEClass::begin(uint32_t freqHz, uint8_t driver, bool fltEnable)
{
    if (freqHz == 0) {
        freqHz = HSE_DEFAULT_FREQ_HZ;
    }
    /* Clock.enableHse() clamps the drive level, configures PF00/PF01,
       starts the crystal and waits for STABLE */
    bool ok = Clock.enableHse(freqHz, driver, fltEnable);
    _freq = ok ? freqHz : Clock.hseHz();
    _on   = ok;
    return ok;
}

void HSEClass::end()
{
    Clock.disableHse();
    _on = false;
}

bool HSEClass::ready()
{
    return Clock.hseReady();
}

bool HSEClass::failed()
{
    return Clock.hseFailed();
}
