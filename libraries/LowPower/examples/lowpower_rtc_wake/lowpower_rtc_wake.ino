/*
  Deep sleep woken by the RTC 1 Hz tick.
  No jumper needed: the RTC keeps running in deep sleep and its second
  interrupt wakes the core, which prints the counter and sleeps again.
*/
#include <LowPower.h>
#include <RTC.h>

volatile unsigned int ticks = 0;

void onSecond() { ticks++; }

void setup() {
    Serial.begin(115200);
    delay(200);

    if (!RTC.begin(RTCClass::CLOCK_LSI)) { Serial.println("RTC begin failed"); while (true) { } }
    RTC.setDateTime(2026, 12, 9, 12, 0, 0);
    RTC.enableSecondTick();
    RTC.onSecond(onSecond);

    Serial.println("sleeping, one wake per second");
}

void loop() {
    unsigned int seen = ticks;
    LowPower.deepSleep();          /* returns on the next 1 Hz tick */
    if (ticks != seen) {
        Serial.print("tick ");
        Serial.print(ticks);
        Serial.print("  ");
        Serial.print(RTC.getHour()); Serial.print(':');
        Serial.print(RTC.getMinute()); Serial.print(':');
        Serial.println(RTC.getSecond());
    }
}
