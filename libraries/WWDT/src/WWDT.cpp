#include "WWDT.h"

WWDTClass WWDT;

/*
  Measured behaviour of this silicon (24 MHz, PCLK/262144):
    - WCNT counts down from the loaded value at PCLK >> (12 + PRS).
    - The reset is raised when the counter reaches 0x3F (63), not 0.
    - So the usable reload range is 0x40..0x7F (64..127) and the real
      timeout is (reload - 63) ticks, i.e. at most 64 ticks.
      This matches the SPL comment "ReloadCnt: 0x41 ~ 0x7F".
*/
static uint32_t wwdtTickHz(uint8_t prs, uint32_t pclkHz) {
    return pclkHz >> (12u + prs);
}

#define WWDT_TERMINAL  63u
#define WWDT_MAX_TICKS 64u

bool WWDTClass::begin(uint32_t timeoutMs) {
    return begin(timeoutMs, 0u);
}

bool WWDTClass::begin(uint32_t timeoutMs, uint32_t windowMs) {
    _armed = false;
    if (timeoutMs == 0) return false;

    uint32_t pclk = cw_clock_pclk_hz();
    if (pclk == 0) return false;

    /* fastest prescaler that still fits the 64 usable ticks -> best resolution */
    uint8_t prs = 7;
    uint32_t ticks = 0;
    bool found = false;
    for (uint8_t i = 0; i < 8; i++) {
        uint32_t hz = wwdtTickHz(i, pclk);
        if (hz == 0) continue;
        uint32_t t = (uint32_t)(((uint64_t)timeoutMs * hz + 999u) / 1000u);
        if (t < 1) t = 1;
        if (t <= WWDT_MAX_TICKS) { prs = i; ticks = t; found = true; }
    }
    if (!found) return false;                 /* too long for this clock */

    uint8_t reload = (uint8_t)(WWDT_TERMINAL + ticks);
    uint32_t hz = wwdtTickHz(prs, pclk);

    _reload    = reload;
    _timeoutMs = (uint32_t)((uint64_t)ticks * 1000u / hz);

    uint8_t win = 127u;
    _windowMs = 0;
    if (windowMs > 0) {
        uint32_t wt = (uint32_t)(((uint64_t)windowMs * hz + 999u) / 1000u);
        if (wt >= ticks) wt = ticks - 1u;
        if (wt == 0) wt = 1;
        win = (uint8_t)(reload - wt);
        _windowMs = (uint32_t)((uint64_t)wt * 1000u / hz);
    }

    CW_SYSCTRL->APBEN2 |= (SYSCTRL_KEY | SYSCTRL_APB2_PERIPH_WWDT);

    CW_WWDT->CR1_f.PRS  = prs;
    CW_WWDT->CR1_f.WINR = win;
    CW_WWDT->CR1_f.IE   = 0u;
    CW_WWDT->SR         = 0u;
    CW_WWDT->CR0_f.WCNT = _reload;
    CW_WWDT->CR0_f.EN   = 1u;
    _armed = true;
    return true;
}

void WWDTClass::feed() {
    if (!_armed) return;
    CW_WWDT->CR0_f.WCNT = _reload;
}

void WWDTClass::stop() {
    CW_WWDT->CR0_f.EN = 0;
    CW_SYSCTRL->APBEN2 = (SYSCTRL_KEY | (CW_SYSCTRL->APBEN2 & ~SYSCTRL_APB2_PERIPH_WWDT));
    _armed = false;
}

bool WWDTClass::causedReset() {
    if ((CW_SYSCTRL->RESETFLAG & SYSCTRL_RESETFLAG_WWDT) == 0) return false;
    CW_SYSCTRL->RESETFLAG = 0u;               /* write 0 clears on this part */
    return true;
}
