/* dac_ramp — ramps the on-chip DAC on PB00 (DAC_OUT1).

   Bonus: PB00 is also ADC1_IN8 (A8), so without any external wire the
   sketch can read the DAC output back through analogRead(A8) and print
   both values — a self-contained DAC sanity check. */

#include <DAC.h>

void setup() {
  Serial.begin(115200);
  DAC.begin(PB00);
}

void loop() {
  for (uint16_t v = 0; v <= 4095; v += 256) {
    DAC.write(PB00, v);
    delay(20);
    int back = analogRead(A8);          // PB00 = ADC1_IN8, 10-bit
    Serial.print("dac ");
    Serial.print(v);
    Serial.print(" adc ");
    Serial.println(back);
    delay(200);
  }
}
