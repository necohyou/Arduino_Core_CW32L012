/*
  EEPROM boot counter
  Counts how many times the board has booted and keeps the number in
  flash, so it survives a reset, a re-plug and a power cycle.
*/
#include <EEPROM.h>

void setup() {
    Serial.begin(115200);
    delay(200);

    uint8_t boots = EEPROM.read(0);
    if (boots == 0xFF) boots = 0;          /* virgin page */
    boots++;
    EEPROM.write(0, boots);
    bool ok = EEPROM.commit();

    Serial.print("boot #");
    Serial.print(boots);
    Serial.print("  commit ");
    Serial.println(ok ? "ok" : "FAILED");

    /* a longer record: 32-bit value stored little endian */
    uint32_t magic = 0x57485859UL;          /* "WHXY" */
    for (int i = 0; i < 4; i++) EEPROM.write(4 + i, (magic >> (8 * i)) & 0xFF);
    EEPROM.commit();

    Serial.print("bytes 4..7: ");
    for (int i = 4; i < 8; i++) { Serial.print(EEPROM.read(i), HEX); Serial.print(' '); }
    Serial.println();
}

void loop() {
}
