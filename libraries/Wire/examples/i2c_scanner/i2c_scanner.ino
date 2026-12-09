/* i2c_scanner — finds devices on the CW32L012 I2C bus.
   Wire = I2C1 (SCL = PB06, SDA = PB07 by default). */

#include <Wire.h>

void setup() {
  Serial.begin(115200);
  Wire.begin();
  Serial.println("I2C scanner");
}

void loop() {
  uint8_t found = 0;
  for (uint8_t addr = 0x08; addr < 0x78; addr++) {
    Wire.beginTransmission(addr);
    if (Wire.endTransmission() == 0) {
      Serial.print("device at 0x");
      Serial.println(addr, HEX);
      found++;
    }
    delay(2);
  }
  if (found == 0) {
    Serial.println("no devices");
  }
  delay(3000);
}
