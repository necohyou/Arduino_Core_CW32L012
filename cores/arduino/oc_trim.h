/*
  oc_trim.h — shared over-clock plan: pre-tuned HSIOSC TRIM codes.

  The chip has no PLL, so every frequency above 32 MHz is the HSI RC
  oscillator dragged away from its factory 96 MHz point by its 11-bit TRIM
  DAC.  The codes below were measured on the bench board (LSE referenced,
  0.5 s RTC windows, HCLK = HSI/1, 4 flash wait states, 5 s settle):

      F_CPU     TRIM     measured      error
      64 MHz    0x6D3    63.96 MHz    -0.07 %
      72 MHz    0x710    71.97 MHz    -0.04 %
      128 MHz   0x7DE   128.08 MHz    +0.07 %
      144 MHz   0x7FA   143.76 MHz    -0.17 %
      147 MHz   0x7FF   146.90 MHz    -0.07 %

  They live here instead of a table in ClockManager.cpp so that the C
  calibrator (clock_cal.cpp) can start from the same numbers: with ref=trim
  the boot plan writes the code and nothing else runs; with ref=lse/lsi/hse
  the closed loop starts from it and only has to remove the RC drift.

  Everything in this block is "super unsafe": the RC is operated far outside
  its characterised range, the flash is read with the maximum wait count and
  the part is outside every datasheet limit.  See extras/clock_oc.md.

  Copyright (c) 2026 WHXY project — CW32L012 Arduino core.
*/

#ifndef CW_OC_TRIM_H
#define CW_OC_TRIM_H

#if   (F_CPU == 144000000L)
#define CW_OC_TRIM_CODE   0x7FAu
#elif (F_CPU == 128000000L)
#define CW_OC_TRIM_CODE   0x7DEu
#elif (F_CPU == 147000000L)
#define CW_OC_TRIM_CODE   0x7FFu
#elif (F_CPU ==  72000000L)
#define CW_OC_TRIM_CODE   0x710u
#elif (F_CPU ==  64000000L)
#define CW_OC_TRIM_CODE   0x6D3u
#endif

/* HSE crystal on the board (frequency reference for ref=hse) */
#ifndef CW_HSE_HZ
#define CW_HSE_HZ         32000000u
#endif

/* nominal frequency of the LSE crystal and of the LSI RC (both 32768 Hz:
   "LSI referenced" means 32768 LSI clocks == one second, so the LSI's own
   +0.5 % error moves the HSI with it instead of being cancelled) */
#ifndef CW_LSI_NOM_HZ
#define CW_LSI_NOM_HZ     32768u
#endif

/* APB divider of the over-clock plans: PCLK must stay inside the 96 MHz
   class even when HCLK is 128 / 144 / 147 MHz */
#define CW_OC_PCLK_DIV    ((F_CPU > 96000000L) ? 2u : 1u)

#ifdef CW_OC_TRIM_CODE
#define CW_TRIM_MODE      1
#endif

#endif /* CW_OC_TRIM_H */
