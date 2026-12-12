/*
  ClockManager.cpp — implementation of the one clock object (see ClockManager.h).

  Register level facts used here (CW32L012 UM V1.4):
    - SYSCTRL_HSI.DIV   code == divider ratio, except 0 == /32
                        (1..10 -> 1..10, 11 -> 12, 12 -> 16, 13 -> 20,
                         14 -> 24, 15 -> 28, 0 -> 32); TRIM must be kept.
    - SYSCTRL_CR0.SYSCLK 0 = HSI, 1 = HSE
    - SYSCTRL_CR0.HCLKPRS / PCLKPRS: power-of-two dividers (n = log2).
    - SYSCTRL_CR2.FLASHWAIT: 0 <= 24 MHz, 1 <= 48 MHz, 2 <= 72 MHz, 3 <= 96 MHz.
    - Every SYSCTRL register except the reset registers needs KEY 0x5A5A in
      the upper half word on each write.
    - Changing the clock tree: raise FLASHWAIT for the higher of old/new HCLK,
      change, then lower FLASHWAIT to the new HCLK (UM 4.5 / 4.5.2).
*/

#include "ClockManager.h"
#include "oc_trim.h"
#include "cw32l012_adc.h"
#include "cw32l012_sysctrl.h"
#include "cw32l012_systick.h"
#include "system_cw32l012.h"

/* ------------------------------------------------------------------ */
/* Boot plan derived from the IDE "HSI Frequency" menu (F_CPU)          */
/* ------------------------------------------------------------------ */
#if   (F_CPU == 96000000L)
#define CW_PLAN_HSI_OSC_HZ   96000000u
#define CW_PLAN_HSI_DIV     1u
#define CW_PLAN_TRIM        0
#elif (F_CPU == 147000000L)
/* Super-unsafe overclock family: the boot plan writes a pre-tuned TRIM code
   (oc_trim.h) straight into SYSCTRL_HSI, so the core starts at the target
   frequency in a few microseconds instead of running the RTC calibration
   loop.  HCLK is the undivided RC output; PCLK is /2 (64/72 MHz) so the APB
   bus stays inside the 96 MHz class for every peripheral.  The optional
   `ref=` menu then decides whether clock_cal.cpp trims the RC again at boot
   against the RTC clock (LSE or LSI) or HSE.  See extras/clock_oc.md. */
#define CW_PLAN_HSI_OSC_HZ   147000000u
#define CW_PLAN_HSI_DIV     1u
#define CW_PLAN_HCLK_DIV    1u
#define CW_PLAN_PCLK_DIV    2u
#define CW_PLAN_TRIM        3
#elif (F_CPU == 144000000L)
#define CW_PLAN_HSI_OSC_HZ   144000000u
#define CW_PLAN_HSI_DIV     1u
#define CW_PLAN_HCLK_DIV    1u
#define CW_PLAN_PCLK_DIV    2u
#define CW_PLAN_TRIM        3
#elif (F_CPU == 128000000L)
#define CW_PLAN_HSI_OSC_HZ   128000000u
#define CW_PLAN_HSI_DIV     1u
#define CW_PLAN_HCLK_DIV    1u
#define CW_PLAN_PCLK_DIV    2u
#define CW_PLAN_TRIM        3
#elif (F_CPU == 72000000L)
/* RC-trim mode: boot directly from the stored code (0x710, 71.97 MHz);
   clock_cal.cpp only runs when the ref= menu asks for a reference source. */
#define CW_PLAN_HSI_OSC_HZ   72000000u
#define CW_PLAN_HSI_DIV     1u
#define CW_PLAN_TRIM        3
#elif (F_CPU == 64000000L)
#define CW_PLAN_HSI_OSC_HZ   64000000u
#define CW_PLAN_HSI_DIV     1u
#define CW_PLAN_TRIM        3
#elif (F_CPU == 48000000L)
#define CW_PLAN_HSI_OSC_HZ   96000000u
#define CW_PLAN_HSI_DIV     2u
#define CW_PLAN_TRIM        0
#elif (F_CPU == 32000000L)
#define CW_PLAN_HSI_OSC_HZ   96000000u
#define CW_PLAN_HSI_DIV     3u
#define CW_PLAN_TRIM        0
#elif (F_CPU == 24000000L)
#define CW_PLAN_HSI_OSC_HZ   96000000u
#define CW_PLAN_HSI_DIV     4u
#define CW_PLAN_TRIM        0
#elif (F_CPU == 16000000L)
#define CW_PLAN_HSI_OSC_HZ   96000000u
#define CW_PLAN_HSI_DIV     6u
#define CW_PLAN_TRIM        0
#elif (F_CPU == 12000000L)
#define CW_PLAN_HSI_OSC_HZ   96000000u
#define CW_PLAN_HSI_DIV     8u
#define CW_PLAN_TRIM        0
#elif (F_CPU == 8000000L)
#define CW_PLAN_HSI_OSC_HZ   96000000u
#define CW_PLAN_HSI_DIV     12u
#define CW_PLAN_TRIM        0
#elif (F_CPU == 6000000L)
#define CW_PLAN_HSI_OSC_HZ   96000000u
#define CW_PLAN_HSI_DIV     16u
#define CW_PLAN_TRIM        0
#elif (F_CPU == 4000000L)
#define CW_PLAN_HSI_OSC_HZ   96000000u
#define CW_PLAN_HSI_DIV     24u
#define CW_PLAN_TRIM        0
#elif (F_CPU == 3000000L)
#define CW_PLAN_HSI_OSC_HZ   96000000u
#define CW_PLAN_HSI_DIV     32u
#define CW_PLAN_TRIM        0
#elif (F_CPU == 1500000L)
/* 1.5 MHz: HSI divider 64 is not a legal ratio, so take 96/16 = 6 MHz and
   divide HCLK by 4 (HCLKPRS); PCLK stays on HCLK.                          */
#define CW_PLAN_HSI_OSC_HZ   96000000u
#define CW_PLAN_HSI_DIV     16u
#define CW_PLAN_HCLK_DIV    4u
#define CW_PLAN_TRIM        0
#else
#error "Unsupported F_CPU: use 1.5/3/6/8/12/16/24/32/48/96 or 64/72/128/144/147 (super unsafe) MHz (board menu)"
#endif

/* boot plan defaults: HCLK = PCLK = SYSCLK unless the plan splits them     */
#ifndef CW_PLAN_HCLK_DIV
#define CW_PLAN_HCLK_DIV    1u
#endif
#ifndef CW_PLAN_PCLK_DIV
#define CW_PLAN_PCLK_DIV    1u
#endif

/* Optional boot-time SYSCLK from HSE: build with
   -DCW_CLOCK_SYSCLK_HSE -DCW_HSE_HZ=<crystal Hz> (default 32 MHz board
   crystal).  F_CPU must then equal the crystal frequency so that the compile
   time constants in the core agree with the running clock. */
#if defined(CW_CLOCK_SYSCLK_HSE)
#ifndef CW_HSE_HZ
#define CW_HSE_HZ   32000000u
#endif
#if (F_CPU != CW_HSE_HZ)
#error "With CW_CLOCK_SYSCLK_HSE, F_CPU must equal CW_HSE_HZ (set both with --build-property)"
#endif
#define CW_PLAN_SYSCLK       CW_SYSCLK_HSE
#define CW_PLAN_HSE_HZ       CW_HSE_HZ
#define CW_PLAN_BOOT_HSE     1
#else
#define CW_PLAN_SYSCLK       CW_SYSCLK_HSI
#define CW_PLAN_HSE_HZ       0u
#endif

ClockManagerClass Clock;

volatile uint32_t cw_cycles_per_us = 4;            /* 4 MHz after reset   */
volatile uint32_t cw_us_per_cycle_q16 = 0;
volatile uint32_t cw_cycles_per_us_q16 = 4u << 16;

/* ------------------------------------------------------------------ */
/* helpers                                                              */
/* ------------------------------------------------------------------ */
namespace {
/* Disable HSE: key-protected CR1 write, HSEEN cleared (same as SPL
   SYSCTRL_HSE_Disable(), without the call). */
inline void hseDisable(void)
{
    CW_SYSCTRL->CR1 = ((CW_SYSCTRL->CR1 & ~SYSCTRL_CR1_KEY_Msk) | SYSCTRL_KEY) &
                      ~SYSCTRL_CR1_HSEEN_Msk;
}

/* HSI divider ratio -> SYSCTRL_HSI.DIV code, 0xFF when not a legal ratio */
inline uint32_t hsiDivCode(uint32_t div)
{
    switch (div) {
        case 32u: return 0u;
        case 1u: case 2u: case 3u: case 4u: case 5u:
        case 6u: case 7u: case 8u: case 9u: case 10u:
            return div;
        case 12u: return 11u;
        case 16u: return 12u;
        case 20u: return 13u;
        case 24u: return 14u;
        case 28u: return 15u;
        default:  return 0xFFu;
    }
}

inline uint32_t log2Exact(uint32_t v)      /* v is a power of two      */
{
    uint32_t n = 0;
    while ((v & 1u) == 0u) {
        v >>= 1;
        n++;
    }
    return n;
}

inline uint32_t hclkOf(const ClockConfig &c)
{
    uint32_t sysclk = (c.sysclk == CW_SYSCLK_HSE) ? c.hseHz
                                                  : c.hsiOscHz / c.hsiDiv;
    return sysclk >> log2Exact(c.hclkDiv);
}

inline void flashWaitFor(uint32_t hclk)
{
    uint32_t w;
    if (hclk <= 24000000u) {
        w = SYSCTRL_FLASHWAIT_24M;
    } else if (hclk <= 48000000u) {
        w = SYSCTRL_FLASHWAIT_48M;
    } else if (hclk <= 72000000u) {
        w = SYSCTRL_FLASHWAIT_72M;
    } else if (hclk <= 96000000u) {
        w = SYSCTRL_FLASHWAIT_96M;
    } else {
        w = 4u << SYSCTRL_CR2_FLASHWAIT_Pos;   /* UM: > 96 MHz -> 4    */
    }
    CW_SYSCTRL->CR2 = SYSCTRL_KEY |
                      ((CW_SYSCTRL->CR2 & ~SYSCTRL_CR2_FLASHWAIT_Msk) | w);

    /* The array's own latency and its accelerators live in FLASH_CR2: WAIT
       [2:0] is 0..3 for one to four cycles, FETCH keeps the array a line
       ahead of the PC and CACHE keeps recently executed lines.  All three
       are written together behind the 0x5A5A key.  Measured on the bench:
       at 147 MHz this takes the frame time of a 4 bpp 128x128 sketch from
       22.7 ms to 19.6 ms.  CR2 reads back as zero (write-only), so this is
       fire-and-forget - never try to read-modify-write it. */
    uint32_t code;
    if (hclk <= 24000000u)      code = 0u;
    else if (hclk <= 48000000u) code = 1u;
    else if (hclk <= 96000000u) code = 2u;
    else                        code = 3u;

    CW_FLASH->CR2 = (0x5A5AUL << FLASH_CR2_KEY_Pos) | code |
                    FLASH_CR2_FETCH_Msk | FLASH_CR2_CACHE_Msk;
}

/* Program the HSI divider, keeping the TRIM value (UM 4.5.2).  Enables
   HSIOSC when it is off and waits for STABLE.  false on timeout. */
bool hsiConfigure(uint32_t divCode)
{
    uint32_t v = CW_SYSCTRL->HSI;
    v = (v & ~SYSCTRL_HSI_DIV_Msk) | (divCode << SYSCTRL_HSI_DIV_Pos);
    CW_SYSCTRL->HSI = v;

    if ((CW_SYSCTRL->CR1 & SYSCTRL_CR1_HSIEN_Msk) == 0u) {
        CW_SYSCTRL->CR1 |= SYSCTRL_KEY | SYSCTRL_CR1_HSIEN_Msk;
    }

    uint32_t to = 0xFFFFu;
    while (((CW_SYSCTRL->HSI & SYSCTRL_HSI_STABLE_Msk) == 0u) && (--to != 0u)) {
    }
    return (CW_SYSCTRL->HSI & SYSCTRL_HSI_STABLE_Msk) != 0u;
}

/* Clock enable / reset registers per bus (bus = periph >> 5) */
volatile uint32_t *const kEnableReg[3] = { &CW_SYSCTRL->AHBEN, &CW_SYSCTRL->APBEN1, &CW_SYSCTRL->APBEN2 };
volatile uint32_t *const kResetReg[3]  = { &CW_SYSCTRL->AHBRST, &CW_SYSCTRL->APBRST1, &CW_SYSCTRL->APBRST2 };

/* Timer prescaler candidate lists for the two restricted families */
const uint32_t kPow2Divs[]    = { 1, 2, 4, 8, 16, 32, 64, 128 };
const uint32_t kHallDivs[]     = { 1, 2, 4, 8 };
const uint32_t kAdcDivs[]      = { 1, 2, 4, 8 };

inline const uint32_t *dividerList(TimerDividerSet set, uint32_t &n)
{
    switch (set) {
        case CW_TIMER_DIV_POW2: n = 8u;  return kPow2Divs;
        case CW_TIMER_DIV_HALL: n = 4u;  return kHallDivs;
        default:                n = 0u;  return nullptr;
    }
}

/* One CR0 write switches the SYSCLK source and both bus dividers together,
   so the core never sees an intermediate (too fast) HCLK.  Returns the
   read-back mismatch of the three fields, 0 on success.                   */
inline uint32_t writeCr0(const ClockConfig &cfg)
{
    const uint32_t fields = SYSCTRL_CR0_SYSCLK_Msk | SYSCTRL_CR0_HCLKPRS_Msk |
                           SYSCTRL_CR0_PCLKPRS_Msk;
    uint32_t cr0 = CW_SYSCTRL->CR0 & ~(SYSCTRL_KEY_MASK | fields);
    cr0 |= SYSCTRL_KEY |
           ((cfg.sysclk == CW_SYSCLK_HSE) ? SYSCTRL_SYSCLKSRC_HSE
                                          : SYSCTRL_SYSCLKSRC_HSI) |
           (log2Exact(cfg.hclkDiv) << SYSCTRL_CR0_HCLKPRS_Pos) |
           (log2Exact(cfg.pclkDiv) << SYSCTRL_CR0_PCLKPRS_Pos);
    CW_SYSCTRL->CR0 = cr0;
    return (CW_SYSCTRL->CR0 ^ cr0) & fields;
}

} /* namespace */

/* ------------------------------------------------------------------ */
/* C API                                                                */
/* ------------------------------------------------------------------ */
extern "C" uint32_t cw_clock_hclk_hz(void) { return Clock.hclkHz(); }
extern "C" uint32_t cw_clock_pclk_hz(void) { return Clock.pclkHz(); }
extern "C" void cw_clock_begin(void) { Clock.begin(); }

extern "C" void cw_clock_set_hsi_osc_hz(uint32_t hz)
{
    Clock.setHsiOscHz(hz);
}

extern "C" void cw_clock_periph_enable(ClockPeriph p)
{
    const uint32_t v = (uint32_t)p;
    if (v < CW_PERIPH_COUNT) {
        *kEnableReg[v >> 5] |= SYSCTRL_KEY | (1u << (v & 0x1Fu));
    }
}

extern "C" void cw_clock_periph_disable(ClockPeriph p)
{
    const uint32_t v = (uint32_t)p;
    if (v < CW_PERIPH_COUNT) {
        volatile uint32_t *en = kEnableReg[v >> 5];
        const uint32_t mask = 1u << (v & 0x1Fu);
        *en = SYSCTRL_KEY | (*en & ~mask);
    }
}

extern "C" void cw_clock_periph_reset(ClockPeriph p)
{
    const uint32_t v = (uint32_t)p;
    if (v < CW_PERIPH_COUNT) {
        volatile uint32_t *rst = kResetReg[v >> 5];
        const uint32_t mask = 1u << (v & 0x1Fu);
        /* APBRST1/AHBRST are active-low: a 0 holds the peripheral in reset.
           The SPL's <periph>_DeInit() writes 0 then 1 (assert, release); the
           old code here wrote 1 then 0, which left the unit reset for good —
           every register read back 0 and every write was dropped. */
        *rst &= ~mask;
        *rst |= mask;
    }
}

extern "C" TimerConfig cw_clock_timer_config(uint32_t targetHz, TimerDividerSet set)
{
    return Clock.timerConfig(targetHz, set);
}

extern "C" AdcConfig cw_clock_adc_config(uint32_t maxAdcClkHz)
{
    return Clock.adcConfig(maxAdcClkHz);
}

/* ------------------------------------------------------------------ */
/* HSE as a frequency reference (used by clock_cal.cpp, ref=hse)          */
/* ------------------------------------------------------------------ */
#ifdef CW_TRIM_MODE   /* only the over-clock entries carry clock_cal.cpp    */
/* SYSCLK -> HSE with HCLK = PCLK = HSE/1.  The calibrator counts one RTC
   window with the core on the crystal, then one with the core on the RC,
   and sets f_HSI = f_HSE * cycles_HSI / cycles_HSE: the ruler's own error
   cancels in the ratio, so the HSE crystal becomes the reference even
   though the RTC keeps running from LSE/LSI.  The RTC must never be
   *clocked* from HSE on this part — feeding 32 MHz into the RTC input
   domain hangs the chip (measured, needs a reset).                       */
extern "C" uint8_t cw_clk_switch_hse(uint32_t hseHz)
{
    static const uint8_t kDrv[4] = { 5u, 2u, 8u, 15u };
    ClockConfig c = Clock.config();
    c.hseHz   = hseHz;
    c.sysclk  = CW_SYSCLK_HSE;
    c.hclkDiv = 1u;
    c.pclkDiv = 1u;

    /* a 32 MHz crystal needs milliseconds to start and enableHse() only
       polls for ~1 ms, so try the four drive levels back to back          */
    for (uint32_t i = 0u; i < 4u; i++) {
        if (Clock.enableHse(hseHz, kDrv[i], false)) {
            return Clock.setConfig(c) ? 1u : 0u;
        }
        hseDisable();
        for (volatile uint32_t d = 0u; d < 40000u; d++) { }   /* ~2 ms      */
    }
    return 0u;
}

/* SYSCLK -> HSI at hsiOscHz (TRIM preserved), HCLK = /1, PCLK = /pclkDiv */
extern "C" uint8_t cw_clk_switch_hsi(uint32_t hsiOscHz, uint32_t pclkDiv)
{
    ClockConfig c = Clock.config();
    c.hsiOscHz = hsiOscHz;
    c.hsiDiv   = 1u;
    c.hseHz    = 0u;
    c.sysclk   = CW_SYSCLK_HSI;
    c.hclkDiv  = 1u;
    c.pclkDiv  = pclkDiv;
    return Clock.setConfig(c) ? 1u : 0u;
}
#endif /* CW_TRIM_MODE */

/* ------------------------------------------------------------------ */
/* ClockManagerClass                                                    */
/* ------------------------------------------------------------------ */
ClockManagerClass::ClockManagerClass()
{
    /* reset state of the chip: HSIOSC 96 MHz on, HSI = /24, SYSCLK = HSI,
       HCLK = /1, PCLK = /1  ->  4 MHz                                  */
    _cfg.hsiOscHz = HSIOSC_VALUE;
    _cfg.hsiDiv   = 24u;
    _cfg.hseHz    = 0u;
    _cfg.sysclk   = CW_SYSCLK_HSI;
    _cfg.hclkDiv  = 1u;
    _cfg.pclkDiv  = 1u;
    _hclk = 4000000u;
    _pclk = 4000000u;
}

void ClockManagerClass::publish(uint32_t hclk, uint32_t pclk)
{
    _hclk = hclk;
    _pclk = pclk;
    SystemCoreClock = hclk;
    /* hclk * 65536 / 1e6 == hclk * 1024 / 15625 (1e6 == 2^6 * 15625), split
       so that every intermediate stays inside 32 bits: a 64-bit division
       would link __udivmoddi4 (~750 B) on Cortex-M0+                       */
    cw_cycles_per_us_q16 = (hclk / 15625u) * 1024u +
                           ((hclk % 15625u) * 1024u) / 15625u;
    if ((hclk % 1000000u) == 0u) {
        /* whole number of MHz: an integer division is exact */
        cw_cycles_per_us     = hclk / 1000000u;
        cw_us_per_cycle_q16  = 0u;
    } else {
        /* fractional MHz crystal: 65536 us / hclk == 64 * 1024000000 / hclk
           (1024000000 = 2^22 * 15625 / 64), rounded, in 32-bit pieces    */
        const uint32_t num = 1024000000u;
        const uint32_t a   = num / hclk;
        const uint32_t r   = num % hclk;
        cw_cycles_per_us     = 0u;
        cw_us_per_cycle_q16  = (a << 6) + ((r << 6) + hclk / 2u) / hclk;
    }
    InitTick(hclk);          /* SysTick @ 1 kHz on the new HCLK           */
}

void ClockManagerClass::begin()
{
#if defined(CW_PLAN_BOOT_HSE)
    /* boot plan "SYSCLK from HSE": start the crystal first; if it does
       not stabilise fall through to the HSI plan below                      */
    if (enableHse(CW_PLAN_HSE_HZ)) {
        ClockConfig c = _cfg;
        c.sysclk  = CW_SYSCLK_HSE;
        c.hclkDiv = 1u;
        c.pclkDiv = 1u;
        if (setConfig(c)) {
            return;
        }
    }
#endif
    /* HSI boot plan: everything below is a compile-time constant, so the
       generic setConfig() / enableHse() code is only linked when a sketch
       reconfigures the clock tree at run time                               */
    const uint32_t hsiHz = CW_PLAN_HSI_OSC_HZ / CW_PLAN_HSI_DIV;
    const uint32_t hclk  = hsiHz / CW_PLAN_HCLK_DIV;
    const uint32_t pclk  = hclk / CW_PLAN_PCLK_DIV;

#if (CW_PLAN_TRIM == 3)
    /* The RC still runs at its factory point (96.9 MHz on this board) until
       the trim write lands, so size the waits for the *higher* of the two
       speeds first and let the tail of begin() lower them again (UM 4.5).  */
    flashWaitFor(97000000u);
    CW_SYSCTRL->HSI = (CW_SYSCTRL->HSI & ~0x7FFu) | CW_OC_TRIM_CODE;
    for (volatile uint32_t d = 0u; d < 400u; d++) { }   /* ~3 us settle */
#else
    flashWaitFor(hsiHz);
#endif

    (void)hsiConfigure(hsiDivCode(CW_PLAN_HSI_DIV));

    _cfg.hsiOscHz = CW_PLAN_HSI_OSC_HZ;
    _cfg.hsiDiv   = CW_PLAN_HSI_DIV;
    _cfg.hseHz    = 0u;
    _cfg.sysclk   = CW_SYSCLK_HSI;
    _cfg.hclkDiv  = CW_PLAN_HCLK_DIV;
    _cfg.pclkDiv  = CW_PLAN_PCLK_DIV;
    (void)writeCr0(_cfg);                     /* HSI, HCLK /n, PCLK /m      */

    flashWaitFor(hclk);
    publish(hclk, pclk);
}

bool ClockManagerClass::setConfig(const ClockConfig &cfg)
{
    uint32_t divCode = hsiDivCode(cfg.hsiDiv);
    if ((divCode == 0xFFu) || (cfg.hsiOscHz == 0u) ||
        (cfg.hclkDiv == 0u) || ((cfg.hclkDiv & (cfg.hclkDiv - 1u)) != 0u) ||
        (cfg.hclkDiv > 128u) ||
        ((cfg.pclkDiv != 1u) && (cfg.pclkDiv != 2u) &&
         (cfg.pclkDiv != 4u) && (cfg.pclkDiv != 8u))) {
        return false;
    }

    const ClockConfig old = _cfg;
    const uint32_t newHclk = hclkOf(cfg);

    /* 1. flash wait states for the fastest clock the core will see during
          the switch.  Step 2 moves the oscillator divider while SYSCLK is
          still driven by that oscillator, so between step 2 and step 3 the
          core runs at the *undivided* new SYSCLK (HCLKPRS still holds the
          old value).  Sizing the waits for the final HCLK only (e.g. 96 MHz
          / 2 = 48 MHz) lets the core read flash at 96 MHz with 48 MHz wait
          states: the fetched word comes back garbage and the chip locks up
          (HardFault, PC 0xfffffffe). */
    const uint32_t newSysclkHz = (cfg.sysclk == CW_SYSCLK_HSE)
                                     ? cfg.hseHz
                                     : cfg.hsiOscHz / cfg.hsiDiv;
    uint32_t peak = _hclk;
    if (newSysclkHz > peak) { peak = newSysclkHz; }
    if (newHclk     > peak) { peak = newHclk; }
    flashWaitFor(peak);

    /* 2. make sure the selected source runs */
    bool ok;
    if (cfg.sysclk == CW_SYSCLK_HSE) {
        ok = hseReady() || ((cfg.hseHz != 0u) && enableHse(cfg.hseHz));
    } else {
        ok = hsiConfigure(divCode);
    }

    /* 3. one CR0 write switches source and both bus dividers together */
    ok = ok && (writeCr0(cfg) == 0u);

    if (!ok) {
        /* put the previous tree back (it was valid when it was applied) */
        if (old.sysclk == CW_SYSCLK_HSI) {
            (void)hsiConfigure(hsiDivCode(old.hsiDiv));
        }
        (void)writeCr0(old);
        flashWaitFor(_hclk);
        return false;
    }

    /* 4. flash wait states for the new HCLK, then publish */
    _cfg = cfg;
    flashWaitFor(newHclk);
    publish(newHclk, newHclk >> log2Exact(cfg.pclkDiv));
    return true;
}

void ClockManagerClass::setHsiOscHz(uint32_t hz)
{
    if ((hz == 0u) || (hz == _cfg.hsiOscHz)) {
        return;
    }
    _cfg.hsiOscHz = hz;
    if (_cfg.sysclk == CW_SYSCLK_HSI) {
        const uint32_t hclk = hclkOf(_cfg);
        flashWaitFor(hclk);           /* trim search ran with waits for 96 MHz */
        publish(hclk, hclk >> log2Exact(_cfg.pclkDiv));
    }
}

/* ------------------------------------------------------------------ */
/* HSE                                                                  */
/* ------------------------------------------------------------------ */
bool ClockManagerClass::enableHse(uint32_t hz, uint8_t driver, bool fltEnable)
{
    /* Same register sequence as the SPL's SYSCTRL_HSE_Enable(), minus its
       64-bit division (8000000000 / fHz), which would link __udivmoddi4
       (~660 B) into every firmware.  DETCNT = 8000 / fMHz == 8000000 /
       (fHz / 1000) for every realistic crystal (a multiple of 1 kHz).      */
    if ((hz < 4000000u) || (hz > 32000000u) || ((hz % 1000u) != 0u)) {
        return false;
    }
    if (driver > 15u) {
        driver = 15u;
    }

    /* OSC_IN / OSC_OUT (PF00 / PF01) as the crystal pins */
    cw_clock_periph_enable(CW_PERIPH_GPIOF);
    CW_GPIOF->ANALOG |= GPIO_PIN_0 | GPIO_PIN_1;

    /* PDRIVER = the SPL's literal 0x00200000 (start-up drive level 2)     */
    CW_SYSCTRL->HSE = SYSCTRL_HSE_PDRIVER_LEVEL2 |
                      ((8000000u / (hz / 1000u)) << SYSCTRL_HSE_DETCNT_Pos) |
                      SYSCTRL_HSE_MODE_OSC |
                      SYSCTRL_HSE_WAITCYCLE_131072 |
                      (uint32_t)driver |
                      (fltEnable ? SYSCTRL_HSE_FLT_OPEN : SYSCTRL_HSE_FLT_CLOSE);
    /* enable HSE together with its clock-fail detection and the automatic
       fallback to HSI 4 MHz (CLKCCS / HSECCS), as the SPL does              */
    CW_SYSCTRL->CR1 |= SYSCTRL_KEY | SYSCTRL_CLKCCSEN | SYSCTRL_HSECCSEN |
                       SYSCTRL_CR1_HSEEN_Msk;

    uint32_t to = 0xFFFFu;
    while (!hseReady() && (--to != 0u)) {
    }
    if (!hseReady()) {
        return false;
    }
    _cfg.hseHz = hz;      /* SYSCLK is switched by setConfig() afterwards */
    return true;
}

void ClockManagerClass::disableHse()
{
    hseDisable();
    _cfg.hseHz = 0u;      /* hardware ignores the request while SYSCLK = HSE */
}

bool ClockManagerClass::hseReady() const
{
    return CW_SYSCTRL->HSE_f.STABLE != 0u;
}

bool ClockManagerClass::hseFailed() const
{
    const uint32_t isr = CW_SYSCTRL->ISR;
    return ((isr & SYSCTRL_FLAG_HSEFAULT) != 0u) ||
           ((isr & SYSCTRL_FLAG_HSEFAIL) != 0u);
}

/* ------------------------------------------------------------------ */
/* Frequencies                                                          */
/* ------------------------------------------------------------------ */
uint32_t ClockManagerClass::hsiHz() const
{
    return _cfg.hsiOscHz / _cfg.hsiDiv;
}

uint32_t ClockManagerClass::hclkHz() const
{
    return _hclk;
}

uint32_t ClockManagerClass::pclkHz() const
{
    return _pclk;
}

uint32_t ClockManagerClass::hseHz() const
{
    return _cfg.hseHz;
}

uint32_t ClockManagerClass::sysclkHz() const
{
    return (_cfg.sysclk == CW_SYSCLK_HSE) ? _cfg.hseHz
                                          : _cfg.hsiOscHz / _cfg.hsiDiv;
}

uint32_t ClockManagerClass::cyclesToUs(uint32_t cycles) const
{
    const uint32_t c = cw_cycles_per_us;
    if (c != 0u) {
        return cycles / c;                      /* exact for whole MHz      */
    }
    return (uint32_t)((((uint64_t)cycles) * cw_us_per_cycle_q16 + 0x8000u) >> 16);
}

uint32_t ClockManagerClass::usToCycles(uint32_t us) const
{
    return (uint32_t)(((((uint64_t)us) * cw_cycles_per_us_q16) + 0x8000u) >> 16);
}

/* ------------------------------------------------------------------ */
/* Calculators                                                          */
/* ------------------------------------------------------------------ */
/* Relative error |a - b| / b in ppm, with 32-bit divisions only: a 64-bit
   division would link __udivmoddi4 (~660 B) on Cortex-M0+.  The reciprocal
   2^32 / b is rounded up, so the result is accurate to about b / 2^32
   (<= 2.3 % for the largest frequency in the tree).                       */
static uint32_t diffPpm(uint32_t a, uint32_t b)
{
    uint32_t diff = (a > b) ? (a - b) : (b - a);
    if (b < 2u) {
        b = 2u;
    }
    const uint32_t inv = (0xFFFFFFFFu / b) + 1u;        /* ceil(2^32 / b) */
    /* y = diff * 2^20 / b ; ppm = y * 1e6 / 2^20 = y - y * 48576 / 2^20 */
    uint32_t y = (uint32_t)((((uint64_t)diff * inv) + 0x800u) >> 12);
    return y - (uint32_t)(((uint64_t)y * 48576u) >> 20);
}

TimerConfig ClockManagerClass::timerConfig(uint32_t targetHz, TimerDividerSet set,
                                           uint32_t maxPeriod) const
{
    const uint32_t f = _pclk;
    TimerConfig best;
    uint64_t bestNum = 0, bestWant = 1;   /* error numerator and its reference */
    bool have = false;

    if (targetHz == 0u) {
        targetHz = 1u;
    }
    if (maxPeriod == 0u) {
        maxPeriod = 1u;
    }
    best.prescaler = 1u;
    best.period    = 1u;
    best.actualHz  = f;
    best.errorPpm  = 0;

    /* One candidate prescaler.  |f - target*div*period| is compared by cross
       multiplication (num1 * want2 < num2 * want1), so no division is needed
       to rank the candidates.  All quantities stay below 2^32 because
       tick >= target and want = target*div*period <= f + div*target/2.   */
    auto consider = [&](uint32_t div) {
        const uint32_t tick = f / div;              /* prescaled clock     */
        if (tick < targetHz) {
            return;                                /* < 1 tick per period */
        }
        const uint32_t period = tick / targetHz +
                                (((tick % targetHz) >= (targetHz - (tick % targetHz))) ? 1u : 0u);
        if (period < 1u) {
            return;
        }
        if (period > maxPeriod) {
            return;
        }
        const uint32_t want = targetHz * div * period;   /* f for zero error */
        const uint32_t num  = (f > want) ? (f - want) : (want - f);
        const bool better  = !have ||
                             ((uint64_t)num * bestWant < (uint64_t)bestNum * want) ||
                             (((uint64_t)num * bestWant == (uint64_t)bestNum * want) &&
                              (period > best.period));
        if (better) {
            have          = true;
            bestNum       = num;
            bestWant      = want;
            best.prescaler = div;
            best.period    = period;
        }
    };

    uint32_t n = 0u;
    const uint32_t *list = dividerList(set, n);
    if (list != nullptr) {
        for (uint32_t i = 0u; i < n; i++) {
            consider(list[i]);
        }
    } else {
        /* any 16-bit prescaler: the optimum is the smallest prescaler that
         * lets the period fit, or one of the next few (finer tick = less
         * rounding error); the power-of-two ratios are always candidates  */
        uint32_t minDiv;
        if (targetHz > f / maxPeriod) {
            minDiv = 1u;                    /* /1 already fits the period    */
        } else {
            const uint32_t per = targetHz * maxPeriod;     /* <= f          */
            minDiv = (f + per - 1u) / per;
        }
        if (minDiv > 65536u) {
            minDiv = 65536u;
        }
        for (uint32_t d = minDiv; (d < minDiv + 4u) && (d <= 65536u); d++) {
            consider(d);
        }
        for (uint32_t i = 0u; i < 8u; i++) {
            if (kPow2Divs[i] >= minDiv) {
                consider(kPow2Divs[i]);
            }
        }
    }

    best.actualHz = f / (best.prescaler * best.period);
    const uint32_t ppm = diffPpm(best.actualHz, targetHz);
    best.errorPpm = (best.actualHz >= targetHz) ? (int32_t)ppm : -(int32_t)ppm;
    return best;
}

UartConfig ClockManagerClass::uartConfig(uint32_t baud) const
{
    UartConfig u;
    const uint32_t uclk = _pclk;

    if (baud == 0u) {
        baud = 1u;
    }
    /* D = 16*BRRI + BRRF = UCLK / baud, rounded to the nearest integer: the
       nearest D minimises |uclk/D - baud| (UM 21.3.3).  BRRI >= 1 -> D >= 16. */
    uint32_t d = (uclk + baud / 2u) / baud;
    if (d < 16u) {
        d = 16u;
    }
    if (d > 1048575u) {                      /* 0xFFFF * 16 + 15            */
        d = 1048575u;
    }
    u.brrInt  = (uint16_t)(d >> 4);
    u.brrFrac = (uint16_t)(d & 15u);
    u.actualBaud = uclk / d;
    const uint32_t ppm = diffPpm(u.actualBaud, baud);
    u.errorPpm = (u.actualBaud >= baud) ? (int32_t)ppm : -(int32_t)ppm;
    return u;
}

SpiConfig ClockManagerClass::spiConfig(uint32_t sckHz, uint32_t maxHz) const
{
    SpiConfig s;
    uint32_t target = sckHz;

    if (target == 0u) {
        target = 1u;
    }
    if (target > maxHz) {
        target = maxHz;                      /* datasheet: SCK max 24 MHz   */
    }
    /* SCK = PCLK / (2*(n+1)); pick the fastest SCK that does not exceed the
       request, so a device is never clocked faster than asked for          */
    uint32_t n = (_pclk + 2u * target - 1u) / (2u * target);   /* >= 1     */
    if (n < 1u) {
        n = 1u;
    }
    if (n > 256u) {
        n = 256u;
    }
    s.prescalerCode = n - 1u;
    s.actualHz     = _pclk / (2u * n);
    return s;
}

AdcConfig ClockManagerClass::adcConfig(uint32_t maxAdcClkHz) const
{
    static const uint32_t kAdcCode[] = {
        ADC_Clk_Div1, ADC_Clk_Div2, ADC_Clk_Div4, ADC_Clk_Div8
    };
    AdcConfig a;

    uint32_t i = 0u;
    while ((i < 3u) && ((_pclk / kAdcDivs[i]) > maxAdcClkHz)) {
        i++;
    }
    a.clkDiv    = kAdcCode[i];
    a.adcClkHz  = _pclk / kAdcDivs[i];
    return a;
}
