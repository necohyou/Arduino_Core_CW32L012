#include "Watchdog.h"

/* key registers of the IWDT */
static const uint32_t kKeyRun     = 0xCCCCu;
static const uint32_t kKeyUnlock  = 0x5555u;
static const uint32_t kKeyLock    = 0x6666u;
static const uint32_t kKeyRefresh = 0xAAAAu;
static const uint32_t kKeyStop1   = 0x5A5Au;
static const uint32_t kKeyStop2   = 0xA5A5u;

/* IWDT clock is nominally 10 kHz; prescaler 4..512 gives the tick rate */
static const uint32_t kIwdtClock = 10000u;
static const uint32_t kPrescalers[8] = { 4u, 8u, 16u, 32u, 64u, 128u, 256u, 512u };

WatchdogClass Watchdog;

bool WatchdogClass::begin(uint32_t timeoutMs) {
    return begin(timeoutMs, false);
}

bool WatchdogClass::begin(uint32_t timeoutMs, bool runInSleep) {
    if (timeoutMs == 0) return false;

    /* pick the finest prescaler whose reload value still fits in 12 bits */
    uint8_t prs = 7;
    uint32_t reload = 0;
    for (uint8_t i = 0; i < 8; i++) {
        uint32_t tickUs = (1000000u * kPrescalers[i]) / kIwdtClock;
        uint32_t count = (timeoutMs * 1000u + tickUs - 1u) / tickUs;
        if (count == 0) count = 1;
        if (count <= 0xFFFu) { prs = i; reload = count; break; }
    }
    if (reload == 0) { prs = 7; reload = 0xFFFu; }

    _timeoutMs = (uint32_t)((uint64_t)reload * kPrescalers[prs] * 1000u / kIwdtClock);

    /* the gate register is key-protected: a plain field write is ignored */
    CW_SYSCTRL->APBEN2 |= (SYSCTRL_KEY | SYSCTRL_APB2_PERIPH_IWDT);
    CW_IWDT->KR = kKeyRun;              /* must run before anything else */
    CW_IWDT->KR = kKeyUnlock;

    uint32_t cr = prs;                  /* PRS in the low bits, reset on overflow */
    if (runInSleep) cr |= IWDT_CR_PAUSE_Msk;
    CW_IWDT->CR    = cr;
    CW_IWDT->ARR   = reload;
    CW_IWDT->WINR  = 0xFFFu;            /* window compare off */
    CW_IWDT->KR    = kKeyLock;
    CW_IWDT->KR    = kKeyRefresh;
    return true;
}

void WatchdogClass::feed() {
    CW_IWDT->KR = kKeyRefresh;
}

void WatchdogClass::stop() {
    CW_IWDT->KR = kKeyStop1;
    CW_IWDT->KR = kKeyStop2;
    CW_SYSCTRL->APBEN2 = (SYSCTRL_KEY | (CW_SYSCTRL->APBEN2 & ~SYSCTRL_APB2_PERIPH_IWDT));
}

bool WatchdogClass::enabled() {
    return (CW_SYSCTRL->APBEN2 & SYSCTRL_APB2_PERIPH_IWDT) != 0;
}

bool WatchdogClass::causedReset() {
    bool hit = (CW_SYSCTRL->RESETFLAG & SYSCTRL_RESETFLAG_IWDT) != 0;
    if (hit) CW_SYSCTRL->RESETFLAG = SYSCTRL_RESETFLAG_IWDT;   /* write 1 clears */
    return hit;
}
