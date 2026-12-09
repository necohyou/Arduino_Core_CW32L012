/*
  Internal temperature sensor demo.
  Prints the raw ADC code, the calibrated Celsius value and a VDDA
  estimate taken from the 1.2 V reference channel.
*/
#include <Temperature.h>

void setup() {
    Serial.begin(115200);
    delay(200);
    Serial.println();
    Serial.println("internal temperature sensor");
    Temperature.begin(3.3f);
}

void loop() {
    uint16_t code = Temperature.raw(8);
    float c  = Temperature.readCelsius(8);
    float f  = Temperature.readFahrenheit(8);
    float vd = Temperature.readVdda(8);

    Serial.print("raw=");   Serial.print(code);
    Serial.print("  ");
    Serial.print(c, 2);     Serial.print(" C / ");
    Serial.print(f, 2);     Serial.print(" F   vdda=");
    Serial.print(vd, 2);    Serial.println(" V");
    delay(1000);
}
