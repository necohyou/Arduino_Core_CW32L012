/*
  WireI2c.h — register-level LPI2C engine for the Wire library.

  Only cw32l012.h: every access goes straight to the I2C_TypeDef registers.
  The SPL's cw32l012_lpi2c.c is no longer used by this core.

  Master: blocking write / read / write-then-repeated-start-read.
  Slave : address match, RXNE / TXE data moves and STOP are handled in
          TwoWire::handleSlaveIrq() (Wire.cpp), this file only configures
          the peripheral.
*/

#ifndef _CW32L012_WIRE_I2C_H_
#define _CW32L012_WIRE_I2C_H_

#include <stdint.h>
#include <stddef.h>
#include "cw32l012.h"

enum : uint8_t {
    kI2cOk      = 0,
    kI2cNack    = 1,   /* address or data not acknowledged          */
    kI2cTimeout = 2,   /* controller did not answer in time          */
    kI2cError   = 3    /* arbitration lost / FIFO / pin-low timeout  */
};

void lpi2cMasterInit(I2C_TypeDef *r, uint32_t pclkHz, uint32_t baud);
void lpi2cSlaveInit(I2C_TypeDef *r, uint8_t addr);
void lpi2cDeinit(I2C_TypeDef *r);
void lpi2cSoftReset(I2C_TypeDef *r);

uint8_t lpi2cWrite(I2C_TypeDef *r, uint8_t addr,
                   const uint8_t *data, size_t len, bool stop);
uint8_t lpi2cRead(I2C_TypeDef *r, uint8_t addr,
                  uint8_t *buf, size_t len, bool stop);
uint8_t lpi2cWriteRead(I2C_TypeDef *r, uint8_t addr,
                       const uint8_t *w, size_t wn,
                       uint8_t *buf, size_t rn, bool stop);

#endif
