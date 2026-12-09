/*
  clock_cal.cpp — HSI RC trim: stored code, plus an optional closed loop.

  The CW32L012 has no PLL.  Every menu entry above 32 MHz is the HSI RC
  oscillator held away from its factory 96 MHz point by its 11-bit TRIM
  DAC.  The 64 / 72 / 128 / 144 / 147 MHz entries are "super unsafe":
  they boot straight from a pre-tuned TRIM code stored in oc_trim.h, which
  was measured on the bench board with 0.5 s LSE-referenced windows.  The
  boot plan in ClockManager.cpp writes that code, so the core reaches its
  frequency in microseconds and needs no RTC at all.

  The `ref=` menu (Frequency Reference) then decides what happens next:

    ref=trim  nothing.  The stored code is used as is; delay()/micros()/
              the UART divisors carry the factory-plus-code error of the
              RC (measured: within +-0.2 % of F_CPU on the bench board).
    ref=lse   closed loop, 0.5 s windows of the LSE crystal.  Best case:
              the trim is corrected for RC spread and temperature.
    ref=lsi   closed loop against the internal LSI RC (nominally 32768 Hz,
              measured +0.5 % on this board).  "LSI referenced" means 32768
              LSI clocks define one second, so the LSI's own error moves the
              HSI with it instead of being cancelled.
    ref=hse   the 32 MHz HSE crystal is the reference, but the RTC cannot
              be clocked from it: feeding 32 MHz into the RTC input domain
              hangs the part (measured, needs a reset).  Instead the RTC
              keeps counting LSE/LSI windows while SYSCLK is switched to
              HSE for a few windows, so

                  f_HSI = f_HSE * cycles(HSI window) / cycles(HSE window)

              and the ruler's own error cancels in the ratio.

  Measurement primitive (unchanged from the previous 64/72 MHz calibrator):
  the RTC interval interrupt defines the windows and SysTick free-runs as a
  24-bit HCLK cycle counter; each wrap increments uwTick, so the snapshot
  (uwTick << 24) + (LOAD - VAL) is an absolute cycle count.

  RTC_IRQHandler lives here (strong, trim builds only): during calibration it
  captures the SysTick snapshot; afterwards it forwards to the RTC library
  hook cw_rtc_irq_forward() when linked, otherwise just clears pending flags.
  The other clock builds never link this file (nothing references it), so the
  RTC library defines the vector there — see RTC.cpp.

  Copyright (c) 2026 WHXY project — CW32L012 Arduino core.
*/

#include "Arduino.h"
#include "cw32l012_systick.h"
#include "cw32l012_rtc.h"
#include "system_cw32l012.h"
#include "oc_trim.h"

#ifdef CW_TRIM_MODE

#ifndef CW_TRIM_REF
#define CW_TRIM_REF         0          /* 0 trim, 1 lse, 2 lsi, 3 hse      */
#endif

/* Core-internal helpers carry C linkage so the C parts of the core (SPL,
   startup vector table) and the libraries see the same symbols. */
extern "C" {
/* RTC library hook: RTC.cpp provides cw_rtc_irq_forward() -> irqDispatch() */
void cw_rtc_irq_forward(void) __attribute__((weak));

/* wiring.cpp: LSE bring-up + the source actually feeding the RTC          */
extern uint8_t cw_lse_enable_robust(void);
extern uint8_t cw_rtc_ref_is_lse;
extern uint8_t cw_lse_stable;

/* ClockManager.cpp: switch SYSCLK to HSE / back to HSI (flash waits are
   handled inside; SysTick is re-armed to 1 kHz, so re-arm it afterwards)  */
extern uint8_t cw_clk_switch_hse(uint32_t hseHz);
extern uint8_t cw_clk_switch_hsi(uint32_t hsiOscHz, uint32_t pclkDiv);
} /* extern "C" */

/* ---- calibration state ------------------------------------------------ */
static volatile uint8_t  s_cal_active;
static volatile uint8_t  s_cal_edge;
static volatile uint32_t s_snap_total;

/* results, inspectable from sketches (super unsafe modes) */
volatile uint32_t cw_trim_locked_trim;      /* final HSI TRIM code          */
volatile int32_t  cw_trim_locked_err;       /* last window error (cycles)   */
volatile uint32_t cw_trim_windows;          /* windows consumed             */
volatile uint8_t  cw_trim_ref_used;         /* 0 trim, 1 LSE, 2 LSI, 3 HSE  */

#define TRIM_LO      0x300u                 /* DAC page floor               */
#define TRIM_HI      0x7FFu                 /* 11-bit DAC top               */
#define MAX_ITER     10u
#define TOL_FINE     ((int32_t)(F_CPU / 2048u))   /* 0.05 % lock band       */

/* Only the trim builds link this object at all (init() calls the calibrator), so
   the vector is defined here in trim mode only; in the other clock modes the
   RTC library defines RTC_IRQHandler itself (see RTC.cpp). */
extern "C" void RTC_IRQHandler(void)
{
    if (s_cal_active) {
        if ((CW_RTC->ISR & (1u << 6)) != 0u) {         /* INTERVAL */
            CW_RTC->KEY_f.KEY = 0xCAu;
            CW_RTC->ICR = ~(1u << 6);
            CW_RTC->KEY_f.KEY = 0x55u;
            /* double-read to close the SysTick wrap race */
            uint32_t w1, w2, v;
            do {
                w1 = uwTick;
                v  = SysTick->VAL;
                w2 = uwTick;
            } while (w1 != w2);
            s_snap_total = (w1 << 24) + (0xFFFFFFUL - v);
            s_cal_edge   = 1;
        }
        return;
    }
    if (cw_rtc_irq_forward) {
        cw_rtc_irq_forward();
        return;
    }
    CW_RTC->KEY_f.KEY = 0xCAu;
    CW_RTC->ICR = 0u;                                  /* write 0: clear all */
    CW_RTC->KEY_f.KEY = 0x55u;
}

#if (CW_TRIM_REF != 0)   /* all of the loop machinery is unused for ref=trim */

static void hsi_set_trim(uint32_t trim)
{
    uint32_t v = CW_SYSCTRL->HSI & ~0x7FFUL;      /* keep DIV field */
    CW_SYSCTRL->HSI = v | (trim & 0x7FFUL);
}

/* SysTick free-runs as a 24-bit HCLK counter; wraps land in uwTick */
static void tick_free_run(void)
{
    SysTick->CTRL = 0;
    SysTick->LOAD = 0xFFFFFFUL;
    SysTick->VAL  = 0;
    uwTick = 0;
    SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_TICKINT_Msk |
                    SysTick_CTRL_ENABLE_Msk;
}

static void wait_edge(void)
{
    while (!s_cal_edge) { }
    s_cal_edge = 0;
}

/* mean of two consecutive RTC windows (the first window of the pair is
   thrown away as settling, so every measurement is >= 1 s old)            */
static uint32_t measure_avg2(void)
{
    uint32_t a, b, c;
    wait_edge(); a = s_snap_total;
    wait_edge(); b = s_snap_total;
    wait_edge(); c = s_snap_total;
    return (((b - a) + (c - b)) >> 1);
}

/* start the RTC on the ruler the ref= menu asks for; returns 1 = LSE,
   2 = LSI (falls back to LSI when the crystal does not start)             */
static void ruler_lsi_on(void)
{
    uint32_t to = 100000u;

    CW_SYSCTRL->LSI |= SYSCTRL_LSI_WAITCYCLE_258;
    CW_SYSCTRL->CR1 |= SYSCTRL_KEY | SYSCTRL_CR1_LSIEN_Msk;
    while (((CW_SYSCTRL->LSI & SYSCTRL_LSI_STABLE_Msk) == 0u) && (--to != 0u)) {
    }
}

static uint8_t ruler_start(uint8_t want)
{
    uint8_t  use_lse = 0u;
    uint32_t src, date, time;
    uint8_t  yy, mo, dd, wk, hh, mi, ss;

    if (want == 2u) {
        ruler_lsi_on();
    } else {
        use_lse = (uint8_t)CW_SYSCTRL->LSE_f.STABLE;
        if (!use_lse) {
            use_lse = cw_lse_enable_robust();
            cw_lse_stable = (uint8_t)CW_SYSCTRL->LSE_f.STABLE;
        }
        if (!use_lse) {
            ruler_lsi_on();
        }
    }
    src = use_lse ? (0u << 8) : (2u << 8);        /* LSE / LSI */
    cw_rtc_ref_is_lse = use_lse;

    cw_clock_periph_enable(CW_PERIPH_RTC);

    /* source write: whole CR1 word, key-unlocked (also clears ACCESS/WINDOW) */
    CW_RTC->KEY_f.KEY = 0xCAu;
    CW_RTC->CR1 = src;
    CW_RTC->KEY_f.KEY = 0x55u;

    date = CW_RTC->DATE;
    time = CW_RTC->TIME;
    yy = (uint8_t)(date >> 16);
    mo = (uint8_t)(date >> 8);
    dd = (uint8_t)date;
    wk = (uint8_t)(date >> 24);
    hh = (uint8_t)(time >> 16);
    mi = (uint8_t)(time >> 8);
    ss = (uint8_t)time;

    if (yy == 0u && mo == 0u && dd == 0u) {
        dd = 0x01u;
        mo = 0x01u;
        yy = 0x00u;
        wk = 0x06u;
    }
    if (hh > 0x23u || mi > 0x59u || ss > 0x59u) {
        hh = mi = ss = 0u;
    }

    /* Same POR gate the SPL RTC_Init() applied: only a power-on reset
       reprograms the calendar; a warm start keeps it running. */
    if ((CW_SYSCTRL->RESETFLAG & 0x0001u) != 0u) {
        CW_RTC->KEY_f.KEY = 0xCAu;
        CW_RTC->CR0_f.START = 0u;
        CW_RTC->CR0_f.H24   = 1u;
        CW_RTC->DATE = ((uint32_t)wk << 24) | ((uint32_t)yy << 16) |
                       ((uint32_t)mo << 8) | (uint32_t)dd;
        CW_RTC->TIME = ((uint32_t)hh << 16) | ((uint32_t)mi << 8) | (uint32_t)ss;
        CW_RTC->CR0_f.START = 1u;
        CW_RTC->KEY_f.KEY = 0x55u;
        CW_SYSCTRL->RESETFLAG &= ~0x0379u;
    }

    /* 0.5 s interval tick */
    CW_RTC->KEY_f.KEY = 0xCAu;
    CW_RTC->CR0_f.INTERVAL = 1u;
    CW_RTC->IER |= (1u << 6);
    CW_RTC->KEY_f.KEY = 0x55u;
    NVIC_EnableIRQ(RTC_IRQn);

    return use_lse ? 1u : 2u;
}

static int32_t clamp_trim(int32_t t)
{
    if (t < (int32_t)TRIM_LO) return (int32_t)TRIM_LO;
    if (t > (int32_t)TRIM_HI) return (int32_t)TRIM_HI;
    return t;
}

#endif /* CW_TRIM_REF != 0 */

/* Q16 scale for the ref=hse ratio: target = cycles_HSE * F_CPU / CW_HSE_HZ */
#define REF_Q16   ((uint32_t)(((uint64_t)F_CPU << 16) / CW_HSE_HZ))

extern "C" void cw_hsi_trim_calibrate(void)
{
#if (CW_TRIM_REF == 0)
    /* ref=trim: the boot plan already wrote the stored code; nothing to do.
       (The clock object was published with F_CPU by Clock.begin().)        */
    cw_trim_locked_trim  = CW_OC_TRIM_CODE;
    cw_trim_ref_used     = 0u;
    cw_trim_windows      = 0u;
#else
    uint8_t  ruler;
#if (CW_TRIM_REF == 3)
    uint8_t  hse_ok = 0u;
#endif
    uint32_t target;
    uint32_t trim = CW_OC_TRIM_CODE;
    uint32_t best = trim;
    int32_t  best_err = 0;
    int32_t  prev_err = 0;
    uint32_t prev_trim = 0u;
    int32_t  slope = 0;
    uint8_t  have_prev = 0u;
    uint8_t  have_best = 0u;

    ruler = ruler_start((uint8_t)CW_TRIM_REF);
    tick_free_run();
    s_cal_active = 1;

#if (CW_TRIM_REF == 3)
    /* measure the crystal first, then come back to the RC */
    if (cw_clk_switch_hse(CW_HSE_HZ)) {
        tick_free_run();
        uint32_t cpw_hse = measure_avg2();
        (void)cw_clk_switch_hsi((uint32_t)F_CPU, CW_OC_PCLK_DIV);
        tick_free_run();
        target  = (uint32_t)(((uint64_t)cpw_hse * REF_Q16) >> 16);
        hse_ok  = 1u;
    }
    if (!hse_ok) {
        /* HSE unusable: fall back to the ruler's own half-second */
        target = (uint32_t)F_CPU / 2u;
        ruler  = cw_rtc_ref_is_lse ? 1u : 2u;
    }
#else
    /* absolute window: one ruler half-second is F_CPU/2 HCLK cycles */
    target = (uint32_t)F_CPU / 2u;
#endif

    hsi_set_trim(trim);
    for (volatile int i = 0; i < 2000; i++) { }    /* ~50 us at the new RC */

    for (uint8_t i = 0u; i < MAX_ITER; i++) {
        int32_t err = (int32_t)measure_avg2() - (int32_t)target;
        cw_trim_windows += 2u;

        if ((!have_best) ||
            ((err < 0 ? -err : err) < (best_err < 0 ? -best_err : best_err))) {
            best      = trim;
            best_err  = err;
            have_best = 1u;
        }
        if ((err < 0 ? -err : err) <= TOL_FINE) {
            break;                                  /* inside the lock band */
        }

        int32_t step;
        if (have_prev) {
            int32_t d_err  = err - prev_err;
            int32_t d_trim = (int32_t)trim - (int32_t)prev_trim;
            if (d_trim != 0) {
                slope = d_err / d_trim;               /* cycles per LSB     */
                if (slope >  2000000) slope =  2000000;
                if (slope < -2000000) slope = -2000000;
            }
            if ((err > 0) != (prev_err > 0)) {
                break;                                /* crossed: bounded   */
            }
        }
        if (slope == 0) {
            /* first move: one LSB towards the target.  The stored code is
               already close, so one step is often the whole job; it also
               measures the local slope for every later step              */
            step = (err > 0) ? -1 : 1;
        } else {
            step = -err / slope;
            if (step >  32) step =  32;
            if (step < -32) step = -32;
            if (step == 0) step = (err > 0) ? -1 : 1;
        }

        prev_err  = err;
        prev_trim = trim;
        have_prev = 1u;

        int32_t nt = clamp_trim((int32_t)trim + step);
        if ((uint32_t)nt == trim) {
            break;                                    /* rail                */
        }
        trim = (uint32_t)nt;
        hsi_set_trim(trim);
    }

    if (have_best) {
        trim = best;
        hsi_set_trim(trim);
    }
    cw_trim_locked_trim = trim;
    cw_trim_locked_err  = best_err;
#if (CW_TRIM_REF == 3)
    cw_trim_ref_used    = hse_ok ? 3u : ruler;
#else
    cw_trim_ref_used    = ruler;
#endif

    /* tear down: interval IT off, SysTick back to the Arduino 1 ms base */
    s_cal_active = 0;
    CW_RTC->KEY_f.KEY = 0xCAu;
    CW_RTC->IER &= ~(1u << 6);
    CW_RTC->ICR = 0u;                  /* clear all RTC flags */
    CW_RTC->KEY_f.KEY = 0x55u;
    NVIC_DisableIRQ(RTC_IRQn);
    uwTick = 0;
    InitTick(SystemCoreClock);

    /* publish F_CPU to the clock object: it re-derives HCLK / PCLK, the
       flash wait states and restarts the 1 ms SysTick                     */
    cw_clock_set_hsi_osc_hz((uint32_t)F_CPU);
#endif
}

#endif /* CW_TRIM_MODE */
