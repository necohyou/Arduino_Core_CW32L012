/*
  SPISlave.h — SPI slave (SPI1 / SPI2 / SPI3) for the CW32L012x8 Arduino core.

  The master library in this package (SPI) covers the master side; this is the
  other half: the CW32L012 behaves as the SPI *slave* and another device clocks
  the bus.

  Chip select: the slave runs in software-NSS mode with the internal NSS level
  forced low (CR1.SSM = 1, SSI = 0).  That keeps the peripheral selected for
  good, so a CS line is not needed at all — wire SCK / MOSI / MISO only.

  Data flow: the library owns both SPI interrupt vectors and keeps a 64-byte
  receive ring plus a 64-byte transmit ring, so a sketch can poll available()
  / read() from loop() or register onReceive() and never miss a byte while it
  is busy elsewhere.

  Pins go through the core PinMux table (core/PinMux.h): every pad the
  datasheet lists for SPIx_SCK / MISO / MOSI is routable.  Defaults match the
  SPI master library:

      SPI1   SCK = PA05   MISO = PA06   MOSI = PA07
      SPI2   SCK = PB13   MISO = PB14   MOSI = PB15
      SPI3   SCK = PA09   MISO = PA10   MOSI = PA11

  Only the instances switched on in the "SPIx" menus exist (boards.txt), the
  same rule the master library follows.
*/

#ifndef SPISLAVE_H
#define SPISLAVE_H

#include <stdint.h>
#include <stddef.h>
#include "Arduino.h"
#include "cw32l012_spi.h"
#include "PinMux.h"

/* mode numbers are the usual CPOL/CPHA pair: 0..3 */
#ifndef SPI_MODE0
#define SPI_MODE0 0x00
#define SPI_MODE1 0x01
#define SPI_MODE2 0x02
#define SPI_MODE3 0x03
#endif

#ifndef CW_HAS_SPI1
#define CW_HAS_SPI1 1
#endif
#ifndef CW_HAS_SPI2
#define CW_HAS_SPI2 0
#endif
#ifndef CW_HAS_SPI3
#define CW_HAS_SPI3 0
#endif

struct SpiSlaveDef {
    SPI_TypeDef     *reg;
    ClockPeriph      periph;
    cw::PinFunction  sckFunc;
    cw::PinFunction  misoFunc;
    cw::PinFunction  mosiFunc;
    uint8_t          sckPin;
    uint8_t          misoPin;
    uint8_t          mosiPin;
    uint8_t          irqn;
};

class SPISlaveClass {
public:
    explicit SPISlaveClass(const SpiSlaveDef &def);

    /* Route the default pads and start listening.  mode = SPI_MODE0..3. */
    bool begin(uint8_t mode = SPI_MODE0);
    /* Same, with explicit pads (sck, mosi, miso — the order a PCB is usually
       described in).  Returns false if a pad cannot carry that signal. */
    bool begin(uint8_t sck, uint8_t mosi, uint8_t miso, uint8_t mode = SPI_MODE0);
    /* Change pads only; call before begin(). */
    bool setPins(uint8_t sck, uint8_t mosi, uint8_t miso);
    void end();

    bool isEnabled() const;

    /* receive side */
    int      available();
    int      peek();
    int      read();
    uint32_t received() const { return _rxCount; }
    bool     overflowed() const { return _overflow; }
    void     clearOverflow() { _overflow = false; }

    /* transmit side: queue bytes the master will clock out of MISO.
       Bytes queue up in RAM; whatever is queued when the master clocks a
       byte goes out, and an empty queue sends 0xFF. */
    size_t   write(const uint8_t *buf, size_t len);
    size_t   write(uint8_t b) { return write(&b, 1); }
    int      freeSpace();

    void     clear();                       /* drop both queues */
    void     onReceive(void (*fn)(void)) { _cb = fn; }

    /* internal — called from the two vectors */
    void     isr();

private:
    void     apply(uint8_t mode);

    const SpiSlaveDef &_def;
    uint8_t  _sck, _mosi, _miso;
    uint8_t  _sckOn, _mosiOn, _misoOn;
    uint8_t  _mode;
    bool     _begun;

    static const uint8_t kSize = 64;
    volatile uint8_t _rxHead, _rxTail, _txHead, _txTail;
    volatile uint32_t _rxCount;
    volatile bool _overflow;
    uint8_t  _rxBuf[kSize];
    uint8_t  _txBuf[kSize];
    void   (*_cb)(void);
};

#if CW_HAS_SPI1
extern SPISlaveClass SPISlave1;
#endif
#if CW_HAS_SPI2
extern SPISlaveClass SPISlave2;
#endif
#if CW_HAS_SPI3
extern SPISlaveClass SPISlave3;
#endif

#endif /* SPISLAVE_H */
