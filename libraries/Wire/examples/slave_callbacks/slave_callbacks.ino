/* slave_callbacks — CW32L012 as I2C slave at address 0x42 on Wire (I2C1).
   Echoes back the number of bytes received in the last master write. */

#include <Wire.h>

volatile uint8_t lastCount = 0;

void onReceive(int count) {
  lastCount = (uint8_t)count;
  while (Wire.available()) {
    Wire.read();   // drain
  }
}

void onRequest() {
  Wire.write(lastCount);
}

void setup() {
  Serial.begin(115200);
  Wire.begin(0x42);        // slave address 0x42 (7-bit)
  Wire.onReceive(onReceive);
  Wire.onRequest(onRequest);
  Serial.println("I2C slave 0x42 ready");
}

void loop() {
  delay(1000);
}
