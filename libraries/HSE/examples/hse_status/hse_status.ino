/*
  hse_status — CW32L012x8 HSE library demo.

  Enables the board's 32 MHz HSE crystal (PF00/PF01), reports stable /
  fault status, then disables it again.
*/

#include <HSE.h>

void setup() {
  Serial.begin(115200);
  while (!Serial) { ; }

  Serial.println("enabling HSE...");
  bool ok = HSE.begin();            // 32 MHz default
  Serial.print("begin() ok: ");
  Serial.println(ok);
  Serial.print("ready(): ");
  Serial.println(HSE.ready());
  Serial.print("failed(): ");
  Serial.println(HSE.failed());
  Serial.print("frequency: ");
  Serial.println(HSE.frequency());

  HSE.end();
  Serial.println("HSE disabled.");
}

void loop() { ; }
