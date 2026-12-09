/*
  spi_slave_echo — SPI3 slave on the CW32L012, exercised by an SPI master.

  Wiring (default SPI3 pads):

      PA09 (SPI3_SCK)  <- master SCK
      PA10 (SPI3_MISO) -> master MISO
      PA11 (SPI3_MOSI) <- master MOSI
      CS is not used: the library holds the internal NSS level low, so the
      peripheral is permanently selected and only three wires are needed.

  Every burst is six bytes.  The sketch queues 0x3C..0x41 on MISO before the
  master starts and checks the six bytes it clocks in against 0xA5 ^ i; both
  directions are reported, so a wiring mistake shows up on one side only.
*/

#include "SPISlave.h"

SPISlaveClass &slave = SPISlave3;

static const size_t kN = 6;

static void armReply()
{
    uint8_t tx[kN];
    for (size_t i = 0; i < kN; i++) {
        tx[i] = (uint8_t)(0x3C + i);
    }
    slave.write(tx, kN);
}

void setup()
{
    Serial.begin(115200);

    bool ok = slave.begin(SPI_MODE0);
    Serial.print("spi3 slave ready: ");
    Serial.println(ok ? 1 : 0);
    Serial.print("enabled=");
    Serial.print(slave.isEnabled() ? 1 : 0);
    Serial.print(" free=");
    Serial.println(slave.freeSpace());

    armReply();
    Serial.println("reply armed: 3C 3D 3E 3F 40 41");
}

void loop()
{
    if (slave.available() < (int)kN) {
        return;
    }

    bool pass = true;
    Serial.print("rx:");
    for (size_t i = 0; i < kN; i++) {
        int v = slave.read();
        Serial.print(' ');
        Serial.print(v, HEX);
        if (v != (int)(0xA5u ^ (uint8_t)i)) {
            pass = false;
        }
    }
    Serial.print(pass ? "  match" : "  MISMATCH");
    Serial.print("  total=");
    Serial.println((unsigned long)slave.received());

    armReply();
}
