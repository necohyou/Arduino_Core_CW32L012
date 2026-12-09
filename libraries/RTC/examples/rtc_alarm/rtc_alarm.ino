/*
  rtc_alarm — CW32L012x8 RTC library demo.

  Alarm A fires every day at 00:00:05 and toggles the LED (PC13);
  the alarm callback runs in interrupt context.
*/

#include <RTC.h>

void onAlarm() {
  digitalWrite(LED_BUILTIN, !digitalRead(LED_BUILTIN));
}

void setup() {
  pinMode(LED_BUILTIN, OUTPUT);
  Serial.begin(115200);

  RTC.begin(RTCClass::CLOCK_LSI);
  RTC.setDateTime(2026, 12, 5, 23, 59, 50);   // just before the alarm

  RTC.setAlarmTime(RTC_ALARM_A, 0, 0, 5);     // 00:00:05, every day
  RTC.onAlarm(onAlarm);
  RTC.enableAlarm(RTC_ALARM_A);
}

void loop() {
  delay(1000);
  Serial.println(RTC.getSecond());
}
