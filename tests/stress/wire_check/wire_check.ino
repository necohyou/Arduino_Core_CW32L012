/*
  wire_check.ino — fast connectivity check for the RP2040 peer bench.

  The old version drove one pin high/low and read the partner pin back,
  which only works when two CW32 pins are jumpered together.  On the RP2040
  bench the SPI and I2C pins go to the RP2040, so the only meaningful check
  is a real transfer:

    UART1  PA02 <-> PA03                8-byte loopback
    SPI1   PA07 -> GP07, GP06 -> PA06   8-byte mirror, expect RX == TX
    I2C1   PB06/PB07 -> GP20/GP21       64-byte write, read back ^ 0xA5

  Output keeps the original tokens so run_bus_stress.ps1 can gate on it:

    WIRE_CHECK_BEGIN
    PAIR UART1 PA2-PA3 LINKED|FAIL
    PAIR SPI1 PA7-PA6 LINKED|FAIL
    PAIR I2C PB6-PB7 LINKED|FAIL
    WIRE_CHECK_RESULT PASS|FAIL
    WIRE_CHECK_END

  This runs once; it is a continuity check, not a stress test.
*/

#include <Arduino.h>
#include <SPI.h>
#include <Wire.h>

static const uint8_t kSpiLen = 8;
static const uint8_t kI2cLen = 64;
static const uint8_t kI2cAddress = 0x42;

static bool checkUart()
{
    const uint8_t tx[8] = {0xA5, 0x5A, 0x01, 0x80, 0xFF, 0x00, 0x3C, 0xC3};
    uint8_t rx[8] = {0};

    Serial1.setPins(PA3, PA2);
    Serial1.begin(115200);
    delay(20);

    Serial1.write(tx, sizeof(tx));
    Serial1.flush();

    uint32_t t0 = millis();
    uint8_t got = 0;
    while (got < sizeof(rx) && (uint32_t)(millis() - t0) < 200UL) {
        if (Serial1.available()) {
            rx[got++] = (uint8_t)Serial1.read();
        }
    }

    return got == sizeof(rx) && memcmp(tx, rx, sizeof(tx)) == 0;
}

static bool checkSpi()
{
    uint8_t tx[kSpiLen];
    uint8_t rx[kSpiLen];

    for (uint8_t i = 0; i < kSpiLen; i++) {
        tx[i] = (uint8_t)(0x11 * (i + 1));
        rx[i] = 0;
    }

    SPI.setPins(PA5, PA6, PA7);
    SPI.begin();
    SPI.beginTransaction(SPISettings(4000000UL, MSBFIRST, SPI_MODE0));

    pinMode(PA4, OUTPUT);
    digitalWrite(PA4, LOW);
    for (uint8_t i = 0; i < kSpiLen; i++) {
        rx[i] = SPI.transfer(tx[i]);
    }
    digitalWrite(PA4, HIGH);

    SPI.endTransaction();
    return memcmp(tx, rx, kSpiLen) == 0;
}

static bool checkI2c()
{
    uint8_t tx[kI2cLen];
    uint8_t rx[kI2cLen] = {0};

    for (uint8_t i = 0; i < kI2cLen; i++) {
        tx[i] = (uint8_t)(0xA0 + i);
    }

    Wire.setPins(PB6, PB7);
    Wire.begin();
    Wire.setClock(100000UL);
    /* The LPI2C engine needs its clock gate and the pins to settle before the
       first START; without this the first transaction can lose its clocks.
       The peer is a bit-banged target, so the first couple of transactions
       after a reset may also land before it has re-synced: give it a few
       tries instead of failing the whole bench. */
    delay(10);

    for (uint8_t attempt = 0; attempt < 6; attempt++) {
        Wire.beginTransmission(kI2cAddress);
        Wire.write(tx, kI2cLen);
        uint8_t st = Wire.endTransmission();
        if (st != 0) {
            Serial.print("I2C_DBG attempt=");
            Serial.print(attempt);
            Serial.print(" wr_status=");
            Serial.println(st);
            delay(5);
            continue;
        }

        uint8_t got = Wire.requestFrom((uint8_t)kI2cAddress, (uint8_t)kI2cLen);
        if (got != kI2cLen) {
            Serial.print("I2C_DBG attempt=");
            Serial.print(attempt);
            Serial.print(" got=");
            Serial.println(got);
            while (Wire.available()) {
                (void)Wire.read();
            }
            delay(5);
            continue;
        }

        bool ok = true;
        int bad = -1;
        for (uint8_t i = 0; i < kI2cLen; i++) {
            rx[i] = (uint8_t)Wire.read();
            if (bad < 0 && rx[i] != (uint8_t)(tx[i] ^ 0xA5)) {
                bad = (int)i;
                ok = false;
            }
        }
        Serial.print("I2C_DBG attempt=");
        Serial.print(attempt);
        Serial.print(" bad=");
        Serial.print(bad);
        Serial.print(" head=");
        for (uint8_t i = 0; i < 4; i++) {
            Serial.print(rx[i], HEX);
            Serial.print(' ');
        }
        Serial.println();
        if (ok) {
            return true;
        }
        delay(5);
    }
    return false;
}

static void runCheck()
{
    Serial.println("WIRE_CHECK_BEGIN");

    bool uartOk = checkUart();
    Serial.print("PAIR UART1 PA2-PA3 ");
    Serial.println(uartOk ? "LINKED" : "FAIL");

    bool spiOk = checkSpi();
    Serial.print("PAIR SPI1 PA7-PA6 ");
    Serial.println(spiOk ? "LINKED" : "FAIL");

    bool i2cOk = checkI2c();
    Serial.print("PAIR I2C PB6-PB7 ");
    Serial.println(i2cOk ? "LINKED" : "FAIL");

    bool all = uartOk && spiOk && i2cOk;
    Serial.print("WIRE_CHECK_RESULT ");
    Serial.println(all ? "PASS" : "FAIL");
    Serial.println("WIRE_CHECK_END");
}

void setup()
{
    Serial.begin(9600);
    Serial.println("WIRE_CHECK_READY");
}

void loop()
{
    if (Serial.available()) {
        char c = (char)Serial.read();
        if (c == 'G' || c == 'g') {
            runCheck();
        }
    }
    delay(1);
}
