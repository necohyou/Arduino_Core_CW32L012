/*
  rtc_calendar — CW32L012x8 RTC library demo.

  Prints the calendar once per second, driven by the RTC 1 Hz interval
  interrupt.  Clock source = LSI by default; switch to LSE (32.768 kHz
  crystal on PC14/PC15) with RTC.begin(RTCClass::CLOCK_LSE) — Serial lives
  on PF06/PF07, so both work at once.
*/

#include <RTC.h>

volatile uint32_t ticks = 0;
void onSecondTick() { ticks++; }

void setup() {
  Serial.begin(115200);
  while (!Serial) { ; }

  RTC.begin(RTCClass::CLOCK_LSE);   // or CLOCK_LSE / CLOCK_HSE / CLOCK_HSI
  RTC.setDateTime(2026, 12, 5, 23, 30, 0);

  RTC.onSecond(onSecondTick);
  RTC.enableSecondTick();
}

void loop() {
  Serial.print("20");
  Serial.print(RTC.getYear() % 100);
  Serial.print('-');
  Serial.print(RTC.getMonth());
  Serial.print('-');
  Serial.print(RTC.getDay());
  Serial.print(' ');
  Serial.print(RTC.getHour());
  Serial.print(':');
  Serial.print(RTC.getMinute());
  Serial.print(':');
  Serial.print(RTC.getSecond());
  Serial.print("  ticks=");
  Serial.println(ticks);
  delay(500);
}
