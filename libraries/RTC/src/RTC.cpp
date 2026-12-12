/*
  RTC.cpp — RTC calendar (LSE / LSI / HSE / HSI selectable) for the
  CW32L012x8 Arduino core.

  Pure register access: the KEY register unlocks the RTC block (0xCA), every
  write is followed by a lock (0x55).  Field layout, see cw32l012.h:

    CR0   INTERVAL[2:0]  H24(3)  START(4)
    CR1   SOURCE[10:8]           (0 LSE, 1 HSE, 2 LSI, 3 HSIOSC)
    CR2   ALARMAEN / ALARMBEN
    TIME  HOUR[23:16] MIN[15:8] SEC[7:0]          (BCD)
    DATE  WEEK[27:24] YEAR[23:16] MONTH[15:8] DAY[7:0]  (BCD)
    ALARMA/B  mask[30:24] HOUR[23:16] MIN[15:8] SEC[7:0]
    IER/ISR/ICR  ALARMA=bit0 ALARMB=bit1 INTERVAL=bit6 (ICR: write 0 clears)
*/

#include "RTC.h"
#include "cw32l012_sysctrl.h"

extern "C" uint8_t cw_lse_enable_robust(void);   /* cores/arduino/wiring.cpp */

RTCClass RTC;

/* ---------------------------- helpers ---------------------------------- */
#define RTC_KEY_UNLOCK   0xCAu
#define RTC_KEY_LOCK     0x55u

#define RTC_IT_ALARMA_BIT    (1u << 0)
#define RTC_IT_ALARMB_BIT    (1u << 1)
#define RTC_IT_INTERVAL_BIT  (1u << 6)

/* the block needs BOTH key words, 0xCA then 0x53 (SPL RTC_UNLOCK).  A single
   0xCA write leaves every register read-only: config is silently dropped and
   the clock just keeps running on its POR defaults.  Same for the lock. */
static inline void rtc_unlock(void) { CW_RTC->KEY_f.KEY = 0xCAu; CW_RTC->KEY_f.KEY = 0x53u; }
static inline void rtc_lock(void)   { CW_RTC->KEY_f.KEY = 0x55u; CW_RTC->KEY_f.KEY = 0x55u; }

static inline uint8_t bin2bcd(uint8_t v) { return (uint8_t)(((v / 10u) << 4) | (v % 10u)); }
static inline uint8_t bcd2bin(uint8_t v) { return (uint8_t)(((v >> 4) * 10u) + (v & 0x0Fu)); }

/* LSI: same sequence as SPL SYSCTRL_LSI_Enable(), with a bounded wait. */
static uint8_t lsi_enable(void)
{
    uint32_t to = 100000u;

    CW_SYSCTRL->LSI |= SYSCTRL_LSI_WAITCYCLE_258;
    CW_SYSCTRL->CR1 |= SYSCTRL_KEY | SYSCTRL_CR1_LSIEN_Msk;
    while (((CW_SYSCTRL->LSI & SYSCTRL_LSI_STABLE_Msk) == 0u) && (--to != 0u)) {
    }
    return (uint8_t)((CW_SYSCTRL->LSI & SYSCTRL_LSI_STABLE_Msk) != 0u);
}

static void rtc_write_time(uint8_t hh, uint8_t mm, uint8_t ss)
{
    rtc_unlock();
    CW_RTC->CR0_f.H24 = 1u;
    CW_RTC->TIME = ((uint32_t)hh << 16) | ((uint32_t)mm << 8) | (uint32_t)ss;
    rtc_lock();
}

static void rtc_write_date(uint8_t yy, uint8_t mo, uint8_t dd, uint8_t wk)
{
    rtc_unlock();
    CW_RTC->DATE = ((uint32_t)wk << 24) | ((uint32_t)yy << 16) |
                   ((uint32_t)mo << 8) | (uint32_t)dd;
    rtc_lock();
}

RTCClass::RTCClass()
    : _src(CLOCK_LSI), _begun(false), _alarmCb(nullptr), _secondCb(nullptr)
{
}

/* Zeller-ish weekday: 0 = Sunday .. 6 = Saturday */
uint8_t RTCClass::weekdayOf(uint16_t year, uint8_t month, uint8_t day)
{
    static const uint16_t t[] = { 0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4 };
    uint16_t y = (month < 3) ? (year - 1) : year;
    return (uint8_t)((y + y / 4 - y / 100 + y / 400 + t[month - 1] + day) % 7u);
}

/* Resolve the IDE menu "RTC Clock Source" into CR1[10:8].  LSE is a crystal
   and may fail to start: on failure fall back to LSI and report the
   effective source through *eff so the object can expose the truth. */
uint32_t RTCClass::clockSelect(ClockSource src, ClockSource *eff)
{
    switch (src) {
    case CLOCK_LSE:
        if (cw_lse_enable_robust()) {
            *eff = CLOCK_LSE;
            return 0u << 8;               /* LSE    */
        }
        (void)lsi_enable();
        *eff = CLOCK_LSI;
        return 2u << 8;                   /* LSI    */
    case CLOCK_HSE:
        *eff = CLOCK_HSE;
        return 1u << 8;                   /* HSE    */
    case CLOCK_HSI:
        *eff = CLOCK_HSI;
        return 3u << 8;                   /* HSIOSC */
    case CLOCK_LSI:
    default:
        (void)lsi_enable();
        *eff = CLOCK_LSI;
        return 2u << 8;                   /* LSI    */
    }
}

/* Power-on programming sequence: stop, set source, restore date/time, start,
   then clear the reset flags so a warm reset will not re-enter this path. */
void RTCClass::programBlock(uint32_t cr1,
                              uint8_t yy, uint8_t mo, uint8_t dd, uint8_t wk,
                              uint8_t hh, uint8_t mi, uint8_t ss)
{
    rtc_unlock();
    CW_RTC->CR0_f.START = 0u;             /* stop while reprogramming */
    rtc_lock();

    rtc_unlock();
    CW_RTC->CR1 = cr1;                    /* source; also clears ACCESS/WINDOW */
    rtc_lock();

    rtc_write_date(yy, mo, dd, wk);
    rtc_write_time(hh, mi, ss);

    rtc_unlock();
    CW_RTC->CR0_f.START = 1u;
    rtc_lock();

    CW_SYSCTRL->RESETFLAG &= ~0x0379u;     /* POR/LVD/IWDT/WWDT/PIN/LOCKUP/SYSRST */
}

bool RTCClass::begin(ClockSource src)
{
    uint32_t    cr1;
    ClockSource eff = src;
    uint32_t    date, time;
    uint8_t     yy, mo, dd, wk, hh, mi, ss;

    cw_clock_periph_enable(CW_PERIPH_RTC);
    cr1 = clockSelect(src, &eff);

    /* keep the running calendar across begin(); start at 2000-01-01
       if the RTC was never initialised */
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
        yy = 0x00u;                       /* BCD -> 2000 */
        wk = weekdayOf(2000, 1, 1);
    }
    if (hh > 0x23u || mi > 0x59u || ss > 0x59u) {
        hh = mi = ss = 0u;
    }

    /* Only a power-on reset re-initialises the RTC; after any other reset
       the block keeps running and must not be touched (same rule the SPL
       RTC_Init() applied). */
    if ((CW_SYSCTRL->RESETFLAG & 0x0001u) != 0u) {
        programBlock(cr1, yy, mo, dd, wk, hh, mi, ss);
    } else {
        /* source change still applies on a warm start - but CR1 is write
           protected while the calendar runs, so stop, retune, restart */
        rtc_unlock();
        CW_RTC->CR0_f.START = 0u;
        rtc_lock();

        rtc_unlock();
        CW_RTC->CR1 = cr1;
        rtc_lock();

        rtc_unlock();
        CW_RTC->CR0_f.START = 1u;
        rtc_lock();
    }

    _src   = eff;
    _begun = true;
    return true;
}

void RTCClass::end()
{
    rtc_unlock();
    CW_RTC->CR0_f.START = 0u;
    rtc_lock();
    _begun = false;
}

/* Days in a month, Gregorian leap rule (2000..2099). */
static uint8_t rtc_days_in_month(uint16_t year, uint8_t month)
{
    static const uint8_t d[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    if (month == 2 && ((year % 4u == 0u) && (year % 100u != 0u))) {
        return 29;
    }
    return d[month - 1];
}

bool RTCClass::setDateTime(uint16_t year, uint8_t month, uint8_t day,
                           uint8_t hour, uint8_t minute, uint8_t second)
{
    if (year < 2000 || year > 2099 || month < 1 || month > 12 ||
        day < 1 || day > rtc_days_in_month(year, month) || hour > 23 ||
        minute > 59 || second > 59) {
        return false;
    }
    if (!setDate(year, month, day)) {
        return false;
    }
    return setTime(hour, minute, second);
}

bool RTCClass::setDate(uint16_t year, uint8_t month, uint8_t day)
{
    if (year < 2000 || year > 2099 || month < 1 || month > 12 ||
        day < 1 || day > rtc_days_in_month(year, month)) {
        return false;
    }
    rtc_write_date(bin2bcd((uint8_t)(year - 2000)), bin2bcd(month),
                   bin2bcd(day), weekdayOf(year, month, day));
    return true;
}

bool RTCClass::setTime(uint8_t hour, uint8_t minute, uint8_t second)
{
    if (hour > 23 || minute > 59 || second > 59) {
        return false;
    }
    rtc_write_time(bin2bcd(hour), bin2bcd(minute), bin2bcd(second));
    return true;
}

uint16_t RTCClass::getYear()
{
    return (uint16_t)(2000u + bcd2bin((uint8_t)(CW_RTC->DATE >> 16)));
}

uint8_t RTCClass::getMonth()
{
    return bcd2bin((uint8_t)(CW_RTC->DATE >> 8));
}

uint8_t RTCClass::getDay()
{
    return bcd2bin((uint8_t)CW_RTC->DATE);
}

uint8_t RTCClass::getHour()
{
    return bcd2bin((uint8_t)(CW_RTC->TIME >> 16));
}

uint8_t RTCClass::getMinute()
{
    return bcd2bin((uint8_t)(CW_RTC->TIME >> 8));
}

uint8_t RTCClass::getSecond()
{
    return bcd2bin((uint8_t)CW_RTC->TIME);
}

uint8_t RTCClass::getWeekday()
{
    /* The RTC hardware only stores the weekday that was written at setDate()
       time; it does not advance the WEEK field when the date rolls over.
       Derive it from the calendar instead, so it stays right across midnight. */
    return weekdayOf(getYear(), getMonth(), getDay());
}

bool RTCClass::setAlarmTime(uint8_t which, uint8_t hour, uint8_t minute,
                            uint8_t second, uint8_t weekMask)
{
    uint32_t mask = 0u;

    if (which > RTC_ALARM_B || hour > 23 || minute > 59 || second > 59) {
        return false;
    }

    /* weekday bits sit at mask[30:24] */
    for (uint8_t i = 0; i < 7u; i++) {
        if ((weekMask & (1u << i)) != 0u) {
            mask |= (1u << (24u + i));
        }
    }

    mask |= ((uint32_t)bin2bcd(hour) << 16) |
            ((uint32_t)bin2bcd(minute) << 8) |
            (uint32_t)bin2bcd(second);

    rtc_unlock();
    if (which == RTC_ALARM_A) {
        CW_RTC->ALARMA = mask;
    } else {
        CW_RTC->ALARMB = mask;
    }
    rtc_lock();
    return true;
}

void RTCClass::enableAlarm(uint8_t which)
{
    if (which > RTC_ALARM_B) {
        return;
    }
    rtc_unlock();
    if (which == RTC_ALARM_A) {
        CW_RTC->CR2_f.ALARMAEN = 1u;
        CW_RTC->IER |= RTC_IT_ALARMA_BIT;
    } else {
        CW_RTC->CR2_f.ALARMBEN = 1u;
        CW_RTC->IER |= RTC_IT_ALARMB_BIT;
    }
    rtc_lock();
    NVIC_EnableIRQ(RTC_IRQn);
}

void RTCClass::disableAlarm(uint8_t which)
{
    if (which > RTC_ALARM_B) {
        return;
    }
    rtc_unlock();
    if (which == RTC_ALARM_A) {
        CW_RTC->CR2_f.ALARMAEN = 0u;
        CW_RTC->IER &= ~RTC_IT_ALARMA_BIT;
    } else {
        CW_RTC->CR2_f.ALARMBEN = 0u;
        CW_RTC->IER &= ~RTC_IT_ALARMB_BIT;
    }
    rtc_lock();
}

void RTCClass::onAlarm(void (*handler)(void))
{
    _alarmCb = handler;
}

bool RTCClass::enableSecondTick(void)
{
    rtc_unlock();
    CW_RTC->CR0_f.INTERVAL = 2u;          /* 1 Hz */
    CW_RTC->IER |= RTC_IT_INTERVAL_BIT;
    rtc_lock();
    NVIC_EnableIRQ(RTC_IRQn);
    return true;
}

void RTCClass::disableSecondTick(void)
{
    rtc_unlock();
    CW_RTC->IER &= ~RTC_IT_INTERVAL_BIT;
    CW_RTC->CR0_f.INTERVAL = 0u;
    rtc_lock();
}

void RTCClass::onSecond(void (*handler)(void))
{
    _secondCb = handler;
}

void RTCClass::irqDispatch()
{
    uint32_t isr = CW_RTC->ISR;

    if ((isr & RTC_IT_ALARMA_BIT) != 0u) {
        rtc_unlock(); CW_RTC->ICR = ~RTC_IT_ALARMA_BIT; rtc_lock();
        if (_alarmCb) {
            _alarmCb();
        }
    }
    if ((isr & RTC_IT_ALARMB_BIT) != 0u) {
        rtc_unlock(); CW_RTC->ICR = ~RTC_IT_ALARMB_BIT; rtc_lock();
        if (_alarmCb) {
            _alarmCb();
        }
    }
    if ((isr & RTC_IT_INTERVAL_BIT) != 0u) {
        rtc_unlock(); CW_RTC->ICR = ~RTC_IT_INTERVAL_BIT; rtc_lock();
        if (_secondCb) {
            _secondCb();
        }
    }
}

/* Core RTC_IRQHandler (cores/arduino/clock_cal.c) forwards here when the
   RTC library is linked, so the core owns the vector and calibration and
   library callbacks cannot collide. */
/* The RTC vector.  In every over-clock build (oc_trim.h defines CW_TRIM_MODE:
   64/72/128/144/147 MHz) the core's clock_cal.c owns RTC_IRQHandler — that
   object is always linked there because the calibrator runs from init() — and
   forwards to cw_rtc_irq_forward().  In every other build nothing pulls
   clock_cal.c.o out of core.a, so the weak Default_Handler alias in the
   startup file would silently win and the first RTC interrupt would hang the
   sketch — the library owns the vector itself there. */
#include "oc_trim.h"
#ifndef CW_TRIM_MODE
extern "C" void RTC_IRQHandler(void)
{
    RTC.irqDispatch();
}
#endif

extern "C" void cw_rtc_irq_forward(void)
{
    RTC.irqDispatch();
}
