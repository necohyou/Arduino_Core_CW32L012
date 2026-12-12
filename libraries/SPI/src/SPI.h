/*
  SPI.h — SPI library for the CW32L012x8 Arduino core.

  Instances are chosen in the "SPIx" menus (boards.txt).  All of them are
  off by default, so enable the one you need in Tools first:

      menu "SPI1 (SPI)"   ->  SPI  = SPI1, default SCK = PA05, MISO = PA06, MOSI = PA07
      menu "SPI2"         ->  SPI2 = SPI2, default SCK = PB13, MISO = PB14, MOSI = PB15
      menu "SPI3"         ->  SPI3 = SPI3, default SCK = PA09, MISO = PA10, MOSI = PA11

  An instance that is switched off in the menu does not exist: no object
  and no pin-table entries enter the firmware.

  Every pad the datasheet lists for SPIx_SCK / MISO / MOSI is routable —
  call before begin():

      SPI.setPins(sck, miso, mosi);      // false if a pad cannot carry it
      SPI.setSCK(pin); SPI.setMISO(pin); SPI.setMOSI(pin);

  The pads are not touched until begin() routes them through PinMux
  (core/PinMux.h).  The crystal pads PF00/PF01 (HSE) and PC14/PC15 (LSE)
  are routable too while the oscillator is off.

  Master mode only (the usual Arduino SPI master API).  Frame size is
  8 bit for transfer()/transfer(buf, n) and 16 bit for transfer16().
  CS is under sketch control (any GPIO, SPI_NSS_Soft), matching the
  Arduino SPI API.

  All peripheral configuration goes through the CW32L012 Standard
  Peripheral Library (SPL).
*/

#ifndef _CW32L012_SPI_H_
#define _CW32L012_SPI_H_

#include <stdint.h>
#include <stddef.h>
#include "Arduino.h"
#include "cw32l012_spi.h"
#include "PinMux.h"

/* MSBFIRST / LSBFIRST come from the core's BitOrder enum (api/Common.h);
   never define them as macros — that would break every later use of the
   enum names (e.g. shiftOut/shiftIn parameter passing). */

#define SPI_MODE0 0x00
#define SPI_MODE1 0x01
#define SPI_MODE2 0x02
#define SPI_MODE3 0x03

/* legacy SPI.setClockDivider() constants (relative to F_CPU) */
#define SPI_CLOCK_DIV2   2
#define SPI_CLOCK_DIV4   4
#define SPI_CLOCK_DIV8   8
#define SPI_CLOCK_DIV16  16
#define SPI_CLOCK_DIV32  32
#define SPI_CLOCK_DIV64  64
#define SPI_CLOCK_DIV128 128

/* Instance switch from the "SPIx" menus (boards.txt -> -DCW_SPLx). */
#ifndef CW_HAS_SPI1
#define CW_HAS_SPI1 1
#endif
#ifndef CW_HAS_SPI2
#define CW_HAS_SPI2 0
#endif
#ifndef CW_HAS_SPI3
#define CW_HAS_SPI3 0
#endif

#if !CW_HAS_SPI1 && !CW_HAS_SPI2 && !CW_HAS_SPI3
#error "SPI is off: enable SPI1 (or SPI2/SPI3) in Tools menu - all SPI instances are off by default"
#endif

class SPISettings {
public:
    SPISettings(uint32_t clock, uint8_t bitOrder, uint8_t dataMode)
        : clockFreq(clock), order(bitOrder), mode(dataMode) {}
    SPISettings()
        : clockFreq(4000000u), order(MSBFIRST), mode(SPI_MODE0) {}

    uint32_t clockFreq;
    uint8_t  order;
    uint8_t  mode;
};

/* Per-instance hardware description. */
struct SpiDef {
    SPI_TypeDef   *reg;
    ClockPeriph  periph;
    cw::PinFunction sckFunc;     /* PinFunction::SPIx_SCK   */
    cw::PinFunction misoFunc;     /* PinFunction::SPIx_MISO  */
    cw::PinFunction mosiFunc;    /* PinFunction::SPIx_MOSI  */
    uint8_t       sckDefault;
    uint8_t       misoDefault;
    uint8_t       mosiDefault;
    uint8_t       dmaTxSrc;      /* DMAClass::Source index of this SPI's TX request */
};

class SPIClass {
public:
    explicit SPIClass(const SpiDef &def);

    void begin();
    void end();

    void beginTransaction(const SPISettings &settings);
    void endTransaction();

    uint8_t transfer(uint8_t data);
    uint16_t transfer16(uint16_t data);
    void transfer(void *buf, size_t count);
    void setTransferBuffer(void *buf, size_t count) { transfer(buf, count); }

    /* transmit-only burst: no echo is waited for, so the bus runs at SCK
       rate; use it for write-only devices (displays, SD, DAC) */
    void write(uint8_t data);
    void write(const void *buf, size_t count);

    /* Transmit-only burst handed to DMA: the buffer is read by the DMA engine
       while the CPU is free to do something else.  writeDma() returns as soon
       as the channel is armed; dmaBusy() tells whether the last byte is still
       on the wire, dmaWait() blocks until it is not and releases the channel.
       Call dmaWait() before touching `buf` again and before dropping CS. */
    bool writeDma(const void *buf, size_t count);
    bool dmaBusy();
    void dmaWait();

    /* legacy API */
    void setBitOrder(uint8_t order);
    void setDataMode(uint8_t mode);
    void setClockDivider(uint8_t div);

    /* optional pin remap, call before begin(); each returns false and
       changes nothing when the pad cannot carry that SPI signal */
    bool setPins(uint8_t sck, uint8_t miso, uint8_t mosi);
    bool setSCK(uint8_t pin);
    bool setMISO(uint8_t pin);
    bool setMOSI(uint8_t pin);

    /* the pins begin() will route */
    uint8_t sckPin() const  { return _sck; }
    uint8_t misoPin() const { return _miso; }
    uint8_t mosiPin() const { return _mosi; }

private:
    void configurePins();
    void applySettings();
    bool route(uint8_t pin, cw::PinFunction f);

    const SpiDef &_def;
    uint8_t _sck, _miso, _mosi;
    uint8_t _sckOn, _misoOn, _mosiOn;   /* routed pads (0xFF = none)      */
    uint32_t _clock;
    uint8_t _order;
    uint8_t _mode;
    bool _begun;
    bool _dmaBusy;
};

#if CW_HAS_SPI1
extern SPIClass SPI;
#endif
#if CW_HAS_SPI2
extern SPIClass SPI2;
#endif
#if CW_HAS_SPI3
extern SPIClass SPI3;
#endif

#endif /* _CW32L012_SPI_H_ */
