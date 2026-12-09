/*
  Watchdog reset demo
  The watchdog is armed for 2 s and fed for the first 5 s, then feeding
  stops on purpose: the board should reset and say so on the next boot.
*/
#include <Watchdog.h>

void setup() {
    Serial.begin(115200);
    delay(200);

    Serial.println();
    Serial.print("reset by watchdog: ");
    Serial.println(Watchdog.causedReset() ? "YES" : "no");

    Watchdog.begin(2000);
    Serial.print("timeout armed at ");
    Serial.print(Watchdog.timeoutMs());
    Serial.println(" ms");
}

void loop() {
    static unsigned long t0 = 0;
    if (t0 == 0) t0 = millis();

    if (millis() - t0 < 5000) {
        Watchdog.feed();
        Serial.print('.');          /* still alive, still feeding */
        delay(100);
    } else {
        Serial.println(" stop feeding - expect a reset");
        while (true) { }            /* hang: the watchdog takes over */
    }
}
