/*
  IRMOD demo: the Serial port (UART3) drives the IR data line, timer 4
  channel 4 provides the 38 kHz style carrier, then the software data bit
  is toggled to show the IRSW path.
*/
#include <IRMOD.h>

void setup() {
    Serial.begin(115200);
    delay(200);
    Serial.println();
    Serial.println("IRMOD demo");

    IRMOD.uart3Carrier(4);
    Serial.print("uart3+t4 cr=0x"); Serial.println(IRMOD.raw(), HEX);

    IRMOD.data(true);
    Serial.print("data high  cr=0x"); Serial.println(IRMOD.raw(), HEX);
    IRMOD.data(false);
    Serial.print("data low   cr=0x"); Serial.println(IRMOD.raw(), HEX);

    IRMOD.begin(0, true);              /* IRSW & GTIM1_CH1, inverted */
    IRMOD.data(true);
    Serial.print("mode0 inv  cr=0x"); Serial.println(IRMOD.raw(), HEX);
}

void loop() {
    delay(1000);
}
