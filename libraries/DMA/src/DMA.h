/*
  DMA.h - 4-channel DMA for CW32L012x8.

  Memory-to-memory copies run in bulk mode with a software trigger,
  peripheral transfers (UART/SPI/ADC...) run in block mode on a hardware
  request.  Everything is polling based; no DMA interrupt is installed.
*/
#pragma once

#include <Arduino.h>

class DMAClass {
public:
    enum { CH1 = 0, CH2, CH3, CH4 };

    void begin();                       /* gates the DMA clock */

    /* memory -> memory, blocking; size is 1, 2 or 4 bytes */
    bool copy(uint8_t channel, const void *src, void *dst, uint32_t count,
              uint8_t size = 1, uint32_t timeoutUs = 100000);

    /*
      generic setup, does not wait.
        peripheral != 0 -> hardware trigger (hardsrc index), block mode
        otherwise       -> bulk mode, started right away
      size is 1, 2 or 4.
    */
    bool start(uint8_t channel, const void *src, void *dst, uint32_t count,
               uint8_t size, bool srcInc, bool dstInc,
               int8_t hardsrc = -1);

    bool busy(uint8_t channel);
    bool done(uint8_t channel);         /* TC flag, cleared by done() */
    void stop(uint8_t channel);
    uint32_t remaining(uint8_t channel);

    /* hardware request sources, mirrors the SPL table */
    enum Source {
        UART1_TX = 1, UART1_RX = 0,
        UART2_TX = 3, UART2_RX = 2,
        UART3_TX = 5, UART3_RX = 4,
        SPI1_TX = 7, SPI1_RX = 6,
        SPI2_TX = 9, SPI2_RX = 8,
        SPI3_TX = 11, SPI3_RX = 10,
        ADC1_SEQ = 12, ADC1_SINGLE = 13,
        ADC2_SEQ = 14, ADC2_SINGLE = 15,
        DAC1 = 16, DAC2 = 17,
    };
};

extern DMAClass DMA;
