/*
  RTC.h — real-time clock / calendar library for the CW32L012x8 Arduino core.

  Clock source is selectable at run time:
      RTC.begin(RTCClass::CLOCK_LSI);   // internal 32.8 kHz RC (default)
      RTC.begin(RTCClass::CLOCK_LSE);   // 32.768 kHz crystal on PC14/PC15
      RTC.begin(RTCClass::CLOCK_HSE);   // HSE (enable it first, see HSE lib)

  NOTE: LSE uses PC14/PC15.  Serial (UART3) lives on PF06/PF07 since v0.0.1,
  so LSE and Serial can be used at the same time.

  Typical use:
      RTC.begin();
      RTC.setDateTime(2026, 12, 5, 23, 30, 0);
      ... RTC.getHour() / RTC.getMinute() ...

  Extras: Alarm A/B and a 1 Hz interval tick, each with an optional
  callback (interrupt driven).  The block is programmed with plain
  register writes (cw32l012_rtc.h is only used as the register map).
*/

#ifndef _CW32L012_RTCLIB_H_
#define _CW32L012_RTCLIB_H_

#include <stdint.h>
#include "Arduino.h"
#include "cw32l012_rtc.h"

/* weekday mask bits for setAlarm() */
#define RTC_WEEK_SUN  (1u << 0)
#define RTC_WEEK_MON  (1u << 1)
#define RTC_WEEK_TUE  (1u << 2)
#define RTC_WEEK_WED  (1u << 3)
#define RTC_WEEK_THU  (1u << 4)
#define RTC_WEEK_FRI  (1u << 5)
#define RTC_WEEK_SAT  (1u << 6)
#define RTC_WEEK_ALL  (0x7Fu)

#define RTC_ALARM_A   0u
#define RTC_ALARM_B   1u

class RTCClass {
public:
    enum ClockSource {
        CLOCK_LSE = 0,
        CLOCK_LSI = 1,
        CLOCK_HSE = 2,
        CLOCK_HSI = 3,
    };

    RTCClass();

    /* enable the RTC calendar on the chosen clock source; keeps the
       current calendar if the RTC was already running, otherwise starts
       at 2000-01-01 00:00:00 */
    bool begin(ClockSource src = CLOCK_LSI);
    void end();

    /* calendar set/get — plain binary values, year 2000..2099 */
    bool setDateTime(uint16_t year, uint8_t month, uint8_t day,
                     uint8_t hour, uint8_t minute, uint8_t second);
    bool setDate(uint16_t year, uint8_t month, uint8_t day);
    bool setTime(uint8_t hour, uint8_t minute, uint8_t second);

    uint16_t getYear();            /* 2000..2099 */
    uint8_t  getMonth();           /* 1..12 */
    uint8_t  getDay();             /* 1..31 */
    uint8_t  getHour();            /* 0..23 */
    uint8_t  getMinute();          /* 0..59 */
    uint8_t  getSecond();          /* 0..59 */
    uint8_t  getWeekday();         /* 0 = Sunday .. 6 = Saturday */

    /* alarm: fires at hour:minute:second on the selected weekdays
       (weekMask is an OR of RTC_WEEK_xxx, default = every day) */
    bool setAlarmTime(uint8_t which, uint8_t hour, uint8_t minute,
                      uint8_t second, uint8_t weekMask = RTC_WEEK_ALL);
    void enableAlarm(uint8_t which);
    void disableAlarm(uint8_t which);
    void onAlarm(void (*handler)(void));

    /* 1 Hz interval tick */
    bool enableSecondTick(void);
    void disableSecondTick(void);
    void onSecond(void (*handler)(void));

    /* which clock source begin() selected */
    ClockSource clockSource() const { return _src; }

    /* called from RTC_IRQHandler */
    void irqDispatch();

private:
    static uint8_t weekdayOf(uint16_t year, uint8_t month, uint8_t day);

    /* begin() 的两个阶段：选源（返回 CR1[10:8]）与上电编程序列 */
    static uint32_t clockSelect(ClockSource src, ClockSource *eff);
    static void     programBlock(uint32_t cr1, uint8_t yy, uint8_t mo, uint8_t dd,
                                 uint8_t wk, uint8_t hh, uint8_t mi, uint8_t ss);

    ClockSource _src;
    bool _begun;

    void (*_alarmCb)(void);
    void (*_secondCb)(void);
};

extern RTCClass RTC;

#endif /* _CW32L012_RTCLIB_H_ */
