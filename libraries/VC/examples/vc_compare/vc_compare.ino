/*
  VC demo: compare the built in reference divider against itself on VC1
  and print the comparator output.  Swap inP/inN to flip the result.
*/
#include <VC.h>

void setup() {
    Serial.begin(115200);
    delay(200);
    Serial.println();
    Serial.println("VC demo");

    VC.refEnable(0);                    /* divider on, default tap */
    VC.begin(VC.VC1, 0, 0, false);
    delay(2);
    Serial.print("vc1 out="); Serial.print(VC.output(VC.VC1));
    Serial.print(" tripped="); Serial.println(VC.tripped(VC.VC1));

    VC.begin(VC.VC1, 0, 1, true);       /* other negative input, hysteresis */
    delay(2);
    Serial.print("vc1 out="); Serial.print(VC.output(VC.VC1));
    Serial.print(" (hyst)  vcref=0x"); Serial.println(CW_VC12REF->REF, HEX);
}

void loop() {
    delay(1000);
    Serial.print("vc1 out="); Serial.println(VC.output(VC.VC1));
}
