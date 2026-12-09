/* master_writer — writes a counter to I2C address 0x50, then reads it back
   with a repeated-start (register pointer write + read, the common pattern).

   Wire = I2C1 (SCL = PB06, SDA = PB07 by default). */

#include <Wire.h>

const uint8_t DEV = 0x50;

void setup() {
  Serial.begin(115200);
  Wire.begin();
  Wire.setClock(100000);   // or 400000 / 1000000
}

void loop() {
  static uint8_t n = 0;

  /* write register pointer 0x02 followed by one data byte */
  Wire.beginTransmission(DEV);
  Wire.write(0x02);
  Wire.write(n);
  uint8_t rc = Wire.endTransmission();

  /* write register pointer 0x02 (no stop), read 2 bytes back */
  Wire.beginTransmission(DEV);
  Wire.write(0x02);
  Wire.endTransmission(false);
  uint8_t got = Wire.requestFrom(DEV, (uint8_t)2, (uint8_t)true);

  Serial.print("wr rc=");
  Serial.print(rc);
  Serial.print(" rd=");
  Serial.print(got);
  while (Wire.available()) {
    Serial.print(' ');
    Serial.print(Wire.read(), HEX);
  }
  Serial.println();

  n++;
  delay(500);
}
