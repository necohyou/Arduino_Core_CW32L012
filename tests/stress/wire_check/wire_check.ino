/*
  wire_check.ino — verify the loopback jumpers used by bus_stress.

  Expected wiring:
    UART1  PA02 (TX)   <-> PA03 (RX)
    SPI1   PA07 (MOSI) <-> PA06 (MISO)
    I2C1   PB06 (SCL)  <-> PB10 (SCL)
    I2C1   PB07 (SDA)  <-> PB11 (SDA)

  This sketch drives one side high/low and reads the other side.  A real
  jumper reads high when driven high and low when driven low.  An open pin
  stays high with the pull-up, and a pin shorted low stays low in both
  phases; both cases are reported as FAIL.

  Output is 9600 8N1 on the DAPLink VCP (UART3, COM7).
*/

#include <Arduino.h>

struct Pair {
    const char *name;
    uint8_t a;
    uint8_t b;
};

static const Pair kPairs[] = {
    {"UART1 PA2-PA3",  PA2, PA3},
    {"SPI1 PA7-PA6",   PA7, PA6},
    {"I2C SCL PB6-PB10", PB6, PB10},
    {"I2C SDA PB7-PB11", PB7, PB11},
};

static bool linked(uint8_t a, uint8_t b)
{
    pinMode(b, INPUT);
    pinMode(a, OUTPUT);
    digitalWrite(a, HIGH);
    delay(5);
    bool highFloat = digitalRead(b) == HIGH;

    pinMode(b, INPUT_PULLUP);
    delay(5);
    bool highPull = digitalRead(b) == HIGH;

    digitalWrite(a, LOW);
    delay(5);
    bool lowFloat = digitalRead(b) == LOW;

    pinMode(b, INPUT_PULLUP);
    delay(5);
    bool lowPull = digitalRead(b) == LOW;

    pinMode(a, INPUT);
    pinMode(b, INPUT);

    /* high must follow high, low must follow low; pull-up variants are
       printed for diagnosis but the driven-high/low pair is the decision. */
    (void)highPull;
    (void)lowPull;
    return highFloat && lowFloat;
}

void setup()
{
    Serial.begin(9600);
    delay(300);

    Serial.println("WIRE_CHECK_READY");
    while (!Serial.available()) {
        delay(1);
    }
    while (Serial.available()) {
        (void)Serial.read();
    }
    Serial.println("WIRE_CHECK_BEGIN");
    bool all = true;
    for (unsigned i = 0; i < sizeof(kPairs) / sizeof(kPairs[0]); i++) {
        bool ok = linked(kPairs[i].a, kPairs[i].b);
        Serial.print("PAIR ");
        Serial.print(kPairs[i].name);
        Serial.println(ok ? " LINKED" : " FAIL");
        if (!ok) {
            all = false;
        }
        delay(20);
    }
    Serial.print("WIRE_CHECK_RESULT ");
    Serial.println(all ? "PASS" : "FAIL");
    Serial.println("WIRE_CHECK_END");
}

void loop()
{
    delay(1000);
}
