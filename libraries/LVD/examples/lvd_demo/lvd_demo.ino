/*
  LVD demo.
  The rail is 3.3 V and the detector steps in 0.4 V increments.
  Arm at 2.2 V (rail above the limit, below = false), then jump to 3.4 V,
  which is above the rail: the comparator output falls and the FALL edged
  interrupt fires once.
*/
#include <LVD.h>

volatile uint32_t trips = 0;

static void onTrip() { trips++; }

void setup() {
    Serial.begin(115200);
    delay(200);
    Serial.println();
    Serial.println("LVD demo");

    LVD.attach(onTrip);

    LVD.begin(2.2f);
    delay(2);
    Serial.print("2.2 V: below="); Serial.print(LVD.below());
    Serial.print(" snapped=");     Serial.print(LVD.threshold(), 1);
    Serial.println(" V");

    LVD.enableInterrupt(true);
    LVD.begin(3.4f);                    /* crossing down from above */
    delay(3);
    Serial.print("3.4 V: below="); Serial.print(LVD.below());
    Serial.print(" isr count=");   Serial.println(trips);
    LVD.enableInterrupt(false);
}

void loop() {
    delay(1500);
    Serial.print("poll below="); Serial.print(LVD.below());
    Serial.print("  isr count="); Serial.print(trips);
    Serial.print("  tripped=");   Serial.println(LVD.tripped());
}
