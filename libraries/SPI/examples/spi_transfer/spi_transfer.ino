/* spi_transfer — SPI master demo for the CW32L012.
   SPI = SPI1 (SCK = PA05, MISO = PA06, MOSI = PA07).
   CS is a plain GPIO (PA04 here), under sketch control.

   For a quick no-device test, jumper PA07 (MOSI) to PA06 (MISO):
   every byte sent should come back unchanged. */

#include <SPI.h>

const uint8_t CS = PA04;

void setup() {
  Serial.begin(115200);
  pinMode(CS, OUTPUT);
  digitalWrite(CS, HIGH);
  SPI.begin();
}

void loop() {
  static uint8_t n = 0;

  SPI.beginTransaction(SPISettings(1000000, MSBFIRST, SPI_MODE0));
  digitalWrite(CS, LOW);
  uint8_t r = SPI.transfer(n);
  digitalWrite(CS, HIGH);
  SPI.endTransaction();

  Serial.print("tx ");
  Serial.print(n, HEX);
  Serial.print(" rx ");
  Serial.println(r, HEX);

  n++;
  delay(250);
}
