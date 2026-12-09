/*
  wiring_shift.cpp — shiftOut() / shiftIn() (bit banged, any pins)
*/

#include "Arduino.h"

void shiftOut(pin_size_t dataPin, pin_size_t clockPin, BitOrder bitOrder, uint8_t val)
{
    uint8_t i;

    for (i = 0; i < 8u; i++) {
        if (bitOrder == LSBFIRST) {
            digitalWrite(dataPin, (val & (1u << i)) ? HIGH : LOW);
        } else {
            digitalWrite(dataPin, (val & (1u << (7u - i))) ? HIGH : LOW);
        }
        digitalWrite(clockPin, HIGH);
        digitalWrite(clockPin, LOW);
    }
}

uint8_t shiftIn(pin_size_t dataPin, pin_size_t clockPin, BitOrder bitOrder)
{
    uint8_t value = 0;
    uint8_t i;

    for (i = 0; i < 8u; i++) {
        digitalWrite(clockPin, HIGH);
        if (bitOrder == LSBFIRST) {
            if (digitalRead(dataPin) == HIGH) {
                value |= (uint8_t)(1u << i);
            }
        } else {
            if (digitalRead(dataPin) == HIGH) {
                value |= (uint8_t)(1u << (7u - i));
            }
        }
        digitalWrite(clockPin, LOW);
    }
    return value;
}
