/*
  Window watchdog demo
  Armed for 1 s with a 400 ms window: feeding only counts when the counter
  has already dropped into the window, feeding early resets the chip.

  Scope for this part is about 64 ticks, so on 96 MHz PCLK the longest
  timeout is only a few hundred ms; this example runs at the default clock.
*/
#include <WWDT.h>

void setup() {
    Serial.begin(115200);
    delay(200);
    Serial.println();
    Serial.print("reset by window watchdog: ");
    Serial.println(WWDT.causedReset() ? "YES" : "no");
    if (!WWDT.begin(1000, 400)) {
        Serial.println("timeout out of range for this clock");
    } else {
        Serial.print("armed "); Serial.print(WWDT.timeoutMs());
        Serial.print(" ms, window "); Serial.print(WWDT.windowMs()); Serial.println(" ms");
    }
}

void loop() {
    static unsigned long t0 = 0;
    if (t0 == 0) t0 = millis();

    if (millis() - t0 < 4000) {
        delay(600);                 /* late enough to be inside the window */
        WWDT.feed();
        Serial.print('.');
    } else {
        Serial.println(" stop feeding - expect a reset");
        while (true) { }
    }
}
