/*
  Wire.h — TWI / I2C library for the CW32L012x8 Arduino core.

  Instances are chosen in the "I2Cx" menus (boards.txt).  Both are off by
  default, so enable the one you need in Tools first:

      menu "I2C1 (Wire)"  ->  Wire  = I2C1, default SCL = PB06, SDA = PB07
      menu "I2C2 (Wire1)" ->  Wire1 = I2C2, default SCL = PB10, SDA = PB11

  An instance that is switched off in the menu does not exist: no object,
  no buffers and no pin-table entries enter the firmware.

  Every pad the datasheet lists for I2Cx_SCL / I2Cx_SDA is routable —
  call before begin():

      Wire.setPins(scl, sda);        // false if a pad cannot carry it
      Wire.setSCL(pin); Wire.setSDA(pin);

  The pads are not touched until begin() routes them through PinMux
  (core/PinMux.h).  The crystal pads PF00/PF01 (HSE) and PC14/PC15 (LSE)
  are routable too while the oscillator is off.

  Master mode: full Arduino Wire API (beginTransmission / write /
  endTransmission / requestFrom / setClock ...).
  Slave mode : begin(address) + onReceive / onRequest, interrupt driven.

  The LPI2C engine lives in WireI2c.cpp and touches only cw32l012.h
  registers — no SPL driver.
*/

#ifndef _CW32L012_WIRE_H_
#define _CW32L012_WIRE_H_

#include <stdint.h>
#include <stddef.h>
#include "Arduino.h"
#include "api/Stream.h"
#include "PinMux.h"

/* Per-transfer staging buffer.  64 bytes covers every device register map we
   ship and half the RAM of the old 128; raise it with -DBUFFER_LENGTH=128 if a
   sketch really moves larger blocks in one transfer. */
#ifndef BUFFER_LENGTH
#define BUFFER_LENGTH 64
#endif

#define WIRE_HAS_END          1
#define WIRE_HAS_SET_CLOCK    1

/* Instance switch from the "I2Cx" menus (boards.txt -> -DCW_I2Cx). */
#ifndef CW_HAS_I2C1
#define CW_HAS_I2C1 1
#endif
#ifndef CW_HAS_I2C2
#define CW_HAS_I2C2 0
#endif

#if !CW_HAS_I2C1 && !CW_HAS_I2C2
#error "Wire is off: enable I2C1 (or I2C2) in Tools menu - both I2C instances are off by default"
#endif

/* Per-instance hardware description. */
struct I2cDef {
    I2C_TypeDef   *reg;
    ClockPeriph  periph;
    IRQn_Type      irq;
    cw::PinFunction sclFunc;     /* PinFunction::I2Cx_SCL */
    cw::PinFunction sdaFunc;     /* PinFunction::I2Cx_SDA */
    uint8_t       sclDefault;
    uint8_t       sdaDefault;
};

class TwoWire : public Stream {
public:
    explicit TwoWire(const I2cDef &def);

    /* master */
    void begin();
    /* slave (7-bit address) */
    void begin(uint8_t address);
    void begin(int address) { begin((uint8_t)address); }
    void end();

    void setClock(uint32_t frequency);
    /* optional pin remap, call before begin(); each returns false and
       changes nothing when the pad cannot carry that I2C signal */
    bool setPins(uint8_t scl, uint8_t sda);
    bool setSCL(uint8_t scl);
    bool setSDA(uint8_t sda);
    uint8_t sclPin() const { return _scl; }
    uint8_t sdaPin() const { return _sda; }

    void beginTransmission(uint8_t address);
    uint8_t endTransmission(bool stop);
    uint8_t endTransmission(void) { return endTransmission(true); }

    uint8_t requestFrom(uint8_t address, uint8_t quantity, uint8_t stop);
    uint8_t requestFrom(uint8_t address, uint8_t quantity, bool stop) {
        return requestFrom(address, quantity, (uint8_t)stop);
    }
    uint8_t requestFrom(uint8_t address, uint8_t quantity) {
        return requestFrom(address, quantity, (uint8_t)true);
    }
    uint8_t requestFrom(int address, int quantity) {
        return requestFrom((uint8_t)address, (uint8_t)quantity, (uint8_t)true);
    }
    uint8_t requestFrom(int address, int quantity, int stop) {
        return requestFrom((uint8_t)address, (uint8_t)quantity, (uint8_t)stop);
    }

    virtual size_t write(uint8_t data);
    virtual size_t write(const uint8_t *data, size_t quantity);
    virtual int available(void);
    virtual int read(void);
    virtual int peek(void);
    virtual void flush(void);

    inline size_t write(unsigned long n) { return write((uint8_t)n); }
    inline size_t write(long n)          { return write((uint8_t)n); }
    inline size_t write(unsigned int n)  { return write((uint8_t)n); }
    inline size_t write(int n)           { return write((uint8_t)n); }
    using Print::write;

    /* slave callbacks */
    void onReceive(void (*handler)(int));
    void onRequest(void (*handler)(void));

    /* internal: called from I2C1_IRQHandler / I2C2_IRQHandler */
    void handleSlaveIrq();

private:
    void configurePins();
    bool route(uint8_t pin, cw::PinFunction f) const;
    void reinitMaster();
    void recoverBus();
    static uint8_t mapStatus(uint8_t st);

    const I2cDef &_def;
    I2C_TypeDef *_i2c;
    uint8_t _scl, _sda;
    uint8_t _sclOn, _sdaOn;   /* routed pads (0xFF = none), see cw::detachPin() */
    uint32_t _clock;

    /* master tx / rx buffers */
    uint8_t _txBuf[BUFFER_LENGTH];
    uint8_t _rxBuf[BUFFER_LENGTH];
    volatile size_t _txLen;
    volatile size_t _rxLen;
    volatile size_t _rxPos;

    /* pending write of endTransmission(false) -> repeated-start read */
    bool _pendingWrite;
    uint8_t _pendingAddr;

    /* slave */
    bool _slaveMode;
    uint8_t _slaveAddr;
    volatile size_t _slaveTxLen;   /* bytes onRequest queued            */
    volatile size_t _slaveTxPos;   /* bytes already pushed to STDR     */
    volatile size_t _slaveRxPos;   /* bytes stored into _rxBuf         */
    volatile bool _slaveReading;   /* last address match was a master read */
    void (*_onReceive)(int);
    void (*_onRequest)(void);
};

#if CW_HAS_I2C1
extern TwoWire Wire;
#endif
#if CW_HAS_I2C2
extern TwoWire Wire1;
#endif

#endif /* _CW32L012_WIRE_H_ */
