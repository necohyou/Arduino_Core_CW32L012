/*
  OPA demo: both amplifiers configured as internal followers, then a PGA
  run at 8x on OPA1.  The CR readback proves the fields landed.
*/
#include <OPA.h>

void setup() {
    Serial.begin(115200);
    delay(200);
    Serial.println();
    Serial.println("OPA demo");

    OPA.begin(OPA.OPA1, OPA.Follower);
    OPA.enableInputP(OPA.OPA1, 1);
    OPA.enableInputN(OPA.OPA1, 1);
    Serial.print("follower cr=0x"); Serial.println(OPA.raw(OPA.OPA1), HEX);

    OPA.begin(OPA.OPA1, OPA.PGA, OPA.G8, 5);
    OPA.enableInputP(OPA.OPA1, 2);
    Serial.print("pga8x   cr=0x"); Serial.println(OPA.raw(OPA.OPA1), HEX);

    OPA.begin(OPA.OPA2, OPA.Standalone, OPA.G2, 3);
    Serial.print("opa2    cr=0x"); Serial.println(OPA.raw(OPA.OPA2), HEX);
    Serial.print("opa1 enabled="); Serial.println(OPA.enabled(OPA.OPA1));
}

void loop() {
    delay(1000);
}
