/*
  HSE.h — external high-speed oscillator (HSE) control library for the
  CW32L012x8 Arduino core.

  The board carries a 32 MHz crystal on PF00/PF01.  The core itself does
  not touch HSE; this library enables / disables it through the SPL so
  user code (for example the RTC library selecting HSE as its clock)
  can use it.

  Typical use:
      HSE.begin();            // enable, default 32 MHz crystal
      if (HSE.ready()) { ... }
      HSE.end();              // disable again

  NOTE: this library only runs the crystal.  To use it as the system
  clock, reconfigure the clock object afterwards:

      ClockConfig cfg   = Clock.config();
      cfg.sysclk        = CW_SYSCLK_HSE;
      cfg.hseHz         = HSE.frequency();
      Clock.setConfig(cfg);        // F_CPU of the build must equal hseHz
*/

#ifndef _CW32L012_HSELIB_H_
#define _CW32L012_HSELIB_H_

#include <stdint.h>
#include "Arduino.h"

#define HSE_DEFAULT_FREQ_HZ   (32000000u)   /* board crystal */

class HSEClass {
public:
    HSEClass();

    /* enable HSE in crystal-oscillator mode.
       freqHz    : actual crystal frequency in Hz (SPL needs it to size
                   the drive/filter settings), default 32 MHz
       driver    : drive level 0..15 (SYSCTRL_HSE_DRIVER_LEVELx), default 5
       fltEnable : digital filter on (1) or off (0), default off */
    bool begin(uint32_t freqHz = HSE_DEFAULT_FREQ_HZ,
               uint8_t driver = 5,
               bool fltEnable = false);

    void end();                    /* disable HSE */
    bool ready();                  /* HSE stable flag */
    bool failed();                 /* HSE fault / fail flag */
    uint32_t frequency() const { return _freq; }
private:
    uint32_t _freq;
    bool _on;
};

extern HSEClass HSE;

#endif /* _CW32L012_HSELIB_H_ */
