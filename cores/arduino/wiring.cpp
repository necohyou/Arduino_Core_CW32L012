/*
  wiring.cpp — init() / millis() / micros() / delay() / delayMicroseconds()

  The clock tree itself is owned by the single clock object (ClockManager,
  see ClockManager.h): init() only tells it to apply the menu-selected
  configuration and then applies the RTC reference.  Every frequency the
  core or a library needs is read from `Clock` afterwards.

  IDE menu "HSI Frequency":
      8/12/16/24/32/48/96 MHz -> HSI 96MHz RC with SPL divider (SYSCTRL_HSIOSC_DIVx)
      72/64 MHz (unsafe)      -> HSI RC TRIM closed loop (clock_cal.cpp):
      the chip has no PLL, so these two are produced by calibrating the RC
      trim against RTC-interrupt/SysTick windows at boot.  Accuracy is
      bounded by the RTC source (LSE crystal: excellent; LSI: a few %) and
      RC drift — hence "unsafe".
  IDE menu "RTC Clock Source" (LSI / LSE) is applied here as well, via
  RTC_SetClockSource().  The RTC is independent of the system clock: it only
  depends on LSI / LSE.  LSE lives on PC14/PC15; Serial (UART3) was moved to
  PF06/PF07 so LSE and Serial no longer clash — both can run at once.
*/

#include "Arduino.h"
#include "cw32l012_systick.h"
#include "cw32l012_rtc.h"
#include "system_cw32l012.h"

extern "C" {
uint8_t cw_rtc_ref_is_lse = 0;   /* actual RTC reference after fallback  */
uint8_t cw_lse_stable    = 0;   /* LSE oscillator stable flag           */
}

/* The 64/72/128/144/147 MHz menu entries boot straight from a pre-tuned
   HSIOSC TRIM code (oc_trim.h); clock_cal.cpp then optionally closes the loop
   against the `ref=` source (trim / rtc / hse) and publishes the
   result to the clock object with Clock.setHsiOscHz(F_CPU). */
#include "oc_trim.h"
#ifdef CW_TRIM_MODE
extern "C" void cw_hsi_trim_calibrate(void);   /* clock_cal.cpp */
#endif

/* Core-internal helpers are C-linkage so the C parts of the core (SPL,
   startup) and the C interface see the same symbol. */
extern "C" {

/* Start the LSE crystal robustly: the SPL's internal wait loop is only
   ~10 ms, too short for a 32.768 kHz crystal.  Try several drive levels
   and poll STABLE for up to ~0.3 s each.  Returns 1 if the crystal
   stabilised.  Shared with the RTC library (RTC.cpp begin()).

   Register sequence copied from SPL SYSCTRL_LSE_Enable(): LSE = 0xA20 |
   drive, then CR1 |= KEY | CLKCCS | LSECCS | LSEEN.  PC14/PC15 are the
   crystal pads and must be analog. */
uint8_t cw_lse_enable_robust(void)
{
    static const uint8_t kDrive[5] = { 5u, 2u, 8u, 15u, 0u };
    uint32_t ok = 0u;

    CW_SYSCTRL->AHBEN |= SYSCTRL_KEY | (1u << 6);        /* GPIOC clock */
    CW_GPIOC->ANALOG |= (3u << 14);                       /* PC14/PC15 */

    for (uint32_t i = 0u; (i < 5u) && (ok == 0u); i++) {
        /* disable (key-protected CR1, LSEEN cleared) */
        CW_SYSCTRL->CR1 = ((CW_SYSCTRL->CR1 & ~SYSCTRL_KEY_MASK) | SYSCTRL_KEY) &
                          ~SYSCTRL_CR1_LSEEN_Msk;

        CW_SYSCTRL->LSE = 0x00000A20u | (uint32_t)kDrive[i];
        CW_SYSCTRL->CR1 |= SYSCTRL_KEY | SYSCTRL_CLKCCSEN |
                           SYSCTRL_CR1_LSECCS_Msk | SYSCTRL_CR1_LSEEN_Msk;

        uint32_t to = (uint32_t)F_CPU / 12U;
        while ((CW_SYSCTRL->LSE_f.STABLE == 0u) && (--to != 0u)) { }
        ok = CW_SYSCTRL->LSE_f.STABLE;
    }
    return (uint8_t)ok;
}

/* Enable the internal 32.8 kHz RC (bounded wait for STABLE). */
static void cw_lsi_enable(void)
{
    uint32_t to = 100000u;

    CW_SYSCTRL->LSI |= SYSCTRL_LSI_WAITCYCLE_258;
    CW_SYSCTRL->CR1 |= SYSCTRL_KEY | SYSCTRL_CR1_LSIEN_Msk;
    while (((CW_SYSCTRL->LSI & SYSCTRL_LSI_STABLE_Msk) == 0u) && (--to != 0u)) {
    }
}

/* Point the RTC at LSE/LSI/HSE/HSIOSC: source lives in CR1[10:8].
   Two rules the datasheet hides: the block must be clocked (APBEN2.RTC) or
   every write is silently dropped, and CR1 is write-protected while the
   calendar runs - stop it, change the source, start it again. */
static void cw_rtc_select_source(uint32_t src)
{
    const uint8_t was_running = (uint8_t)CW_RTC->CR0_f.START;

    cw_clock_periph_enable(CW_PERIPH_RTC);

    if (was_running != 0u) {
        CW_RTC->KEY_f.KEY = 0xCAu;
        CW_RTC->KEY_f.KEY = 0x53u;
        CW_RTC->CR0_f.START = 0u;
        CW_RTC->KEY_f.KEY = 0x55u;
        CW_RTC->KEY_f.KEY = 0x55u;
    }

    CW_RTC->KEY_f.KEY = 0xCAu;
    CW_RTC->KEY_f.KEY = 0x53u;
    CW_RTC->CR1 = src;
    CW_RTC->KEY_f.KEY = 0x55u;
    CW_RTC->KEY_f.KEY = 0x55u;

    if (was_running != 0u) {
        CW_RTC->KEY_f.KEY = 0xCAu;
        CW_RTC->KEY_f.KEY = 0x53u;
        CW_RTC->CR0_f.START = 1u;
        CW_RTC->KEY_f.KEY = 0x55u;
        CW_RTC->KEY_f.KEY = 0x55u;
    }
}

} /* extern "C" */

void init(void)
{
    /* clock tree: HSIOSC/HSI divider, SYSCLK source, HCLK/PCLK dividers and
       flash wait states — all owned by the clock object */
    cw_clock_begin();

    /* RTC clock source from IDE menu.  LSE uses the SPL's oscillator
       settings (RTC library uses the same LEVEL5 drive); if the crystal
       fails to stabilise, fall back to LSI so RTC keeps a reference. */
#ifdef CW_RTC_LSE
    if (cw_lse_enable_robust()) {
        cw_rtc_select_source(0u << 8);       /* LSE */
        cw_rtc_ref_is_lse = 1;
    } else {
        cw_lsi_enable();
        cw_rtc_select_source(2u << 8);       /* LSI */
        cw_rtc_ref_is_lse = 0;
    }
    cw_lse_stable = (uint8_t)CW_SYSCTRL->LSE_f.STABLE;
#else
    cw_lsi_enable();
    cw_rtc_select_source(2u << 8);           /* LSI */
    cw_rtc_ref_is_lse = 0;
    cw_lse_stable = 0;
#endif

#ifdef CW_TRIM_MODE
    /* RC trim closed loop against RTC windows (see clock_cal.cpp).  It ends
       with Clock.setHsiOscHz(F_CPU): the clock object then lowers the flash
       wait states to the 72 MHz band and restarts the 1 ms SysTick. */
    cw_hsi_trim_calibrate();
#endif
}

/* ------------------------------------------------------------------ */
unsigned long millis(void)
{
    return (unsigned long)GetTick();
}

unsigned long micros(void)
{
    uint32_t m, t;
    do {
        m = GetTick();
        t = SysTick->VAL;
    } while (m != GetTick());

    uint32_t ticks = (SysTick->LOAD + 1U) - t;   /* elapsed HCLK cycles in this 1 ms */
    uint32_t cppu = cw_cycles_per_us;
    uint32_t us   = cppu ? (ticks / cppu)                          /* whole MHz: exact   */
                        : (uint32_t)((((uint64_t)ticks * cw_us_per_cycle_q16) + 0x8000u) >> 16);
    return (unsigned long)(m * 1000UL + us);
}

void delay(unsigned long ms)
{
    unsigned long start = GetTick();
    while ((GetTick() - start) < ms) {
        yield();
    }
}

void delayMicroseconds(unsigned int us)
{
    uint32_t ticks, start;

    if (us == 0u) {
        return;
    }
    if (us >= 1000u) {
        delay((unsigned long)(us / 1000u));
        us %= 1000u;
        if (us == 0u) {
            return;
        }
    }

    ticks = (uint32_t)((((uint64_t)us * cw_cycles_per_us_q16) + 0x8000u) >> 16);
    start = SysTick->VAL;
    while (((start - SysTick->VAL) & 0xFFFFFFUL) < ticks) {
        /* SysTick counts down; plain subtraction covers one reload wrap */
    }
}

/* ------------------------------------------------------------------ */
/* HardFault forensics: capture the stacked PC/LR so a crash can be
   diagnosed post-mortem via SWD (probe-rs read). */
/* __attribute__((used)): only referenced from the inline asm below, which
   LTO cannot see — without it the internaliser drops the variables. */
__attribute__((used)) volatile uint32_t g_fault_pc, g_fault_lr, g_fault_sp, g_fault_psr;

__attribute__((naked)) void HardFault_Handler(void)
{
    __asm volatile(
        "mov  r1, lr        \n"
        "movs r2, #4        \n"
        "tst  r1, r2        \n"
        "bne  1f            \n"
        "mrs  r0, msp       \n"
        "b    2f            \n"
        "1: mrs r0, psp     \n"
        "2:                 \n"
        "ldr  r3, =g_fault_sp \n"
        "str  r0, [r3]      \n"
        "ldr  r1, [r0, #24] \n"
        "ldr  r3, =g_fault_pc \n"
        "str  r1, [r3]      \n"
        "ldr  r1, [r0, #20] \n"
        "ldr  r3, =g_fault_lr \n"
        "str  r1, [r3]      \n"
        "ldr  r1, [r0, #28] \n"
        "ldr  r3, =g_fault_psr \n"
        "str  r1, [r3]      \n"
        "3: b 3b            \n"
    );
}

/* ------------------------------------------------------------------ */
__attribute__((weak)) void yield(void) {}
__attribute__((weak)) void initVariant(void) {}
__attribute__((weak)) void analogReference(uint8_t mode) { (void)mode; }
