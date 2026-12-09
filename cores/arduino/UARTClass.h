/*
  UARTClass.h — Arduino HardwareSerial for any CW32L012 UART on any pad
  that carries its signals.

  Instances are chosen in the "UARTx" menus (boards.txt):

      menu "UART1 (Serial1)"  ->  Serial1 = UART1, default TX = PA02, RX = PA03
      menu "UART2 (Serial2)"  ->  Serial2 = UART2, default TX = PB00, RX = PB01
      menu "UART3 (Serial)"   ->  Serial3 = UART3, default TX = PF07, RX = PF06
                                   and `Serial` refers to it unless the
                                   "Serial Backend = Segger RTT" menu makes
                                   `Serial` the RTT port instead.

  An instance that is switched off in the menu does not exist: no object,
  no receive buffer, no interrupt handler, no code — a sketch that names it
  fails to compile with "not declared", which is the intended signal.

  Every pad the datasheet lists for UARTx_TXD / UARTx_RXD is routable:

      Serial1.setPins(rx, tx);       // before begin(); false if not routable
      Serial1.setRx(pin); Serial1.setTx(pin);

  The pads are not touched until begin() calls PinMux (core/PinMux.h),
  which configures the GPIO mode and writes the alternate-function number.
  The HSE/LSE crystal pads (PF00/PF01, PC14/PC15) are routable too, as long
  the oscillator is off; while it runs, setPins() returns false for them.

  Receive is interrupt driven into a per-instance ring buffer, transmit is
  polled.  The pin tables live in PinMuxTables.h (generated).
*/

#pragma once

#include "Arduino.h"
#include "api/HardwareSerial.h"
#include "cw32l012_uart.h"
#include "PinMux.h"

/* Per-instance hardware description.  constexpr: the compiler folds every
   access to it that is made through a known object. */
struct UartDef {
    UART_TypeDef   *reg;       /* peripheral base                             */
    ClockPeriph    periph;     /* clock gate                                  */
    IRQn_Type      irq;
    cw::PinFunction rxFunc;     /* PinFunction::UARTx_RXD                      */
    cw::PinFunction txFunc;     /* PinFunction::UARTx_TXD                      */
    uint8_t        rxDefault;   /* Arduino pin used unless setPins() says else */
    uint8_t        txDefault;
};

class UARTClass : public arduino::HardwareSerial
{
public:
    explicit UARTClass(const UartDef &def);

    void begin(unsigned long baudrate) override;
    void begin(unsigned long baudrate, uint16_t config) override;
    void end() override;
    int available(void) override;
    int peek(void) override;
    int read(void) override;
    void flush(void) override;
    size_t write(uint8_t c) override;
    int availableForWrite(void) override;
    using arduino::Print::write;
    operator bool() override;

    /* pin remap, call before begin(); returns false and changes nothing
       when a pad cannot carry that UART signal or an oscillator owns it */
    bool setPins(uint8_t rx, uint8_t tx);
    bool setRx(uint8_t rx);
    bool setTx(uint8_t tx);

    /* the pins begin() will route (defaults or the last setPins()) */
    uint8_t rxPin() const { return _rx; }
    uint8_t txPin() const { return _tx; }

    /* interrupt body, called from the UARTx_IRQHandler stub */
    void irq();

private:
    void txWait();
    bool pinFree(uint8_t pin) const;

    const UartDef &_def;
    uint8_t  _rx;
    uint8_t  _tx;
    uint8_t  _rxOn;       /* pads currently routed (0xFF = none): released    */
    uint8_t  _txOn;       /* by end() / before a move, see cw::detachPin()    */
    bool     _begun;

    /* Receive ring buffer.  64 bytes at 115200 baud still leaves ~5.5 ms of
       slack between polls, which covers the usual "read a line per loop()"
       pattern.  Sketches that stream large bursts can raise it from the
       build flags: -DCW_RXBUF_SIZE=256. */
#ifndef CW_RXBUF_SIZE
#define CW_RXBUF_SIZE 64u
#endif
    static const uint16_t kBufMask = CW_RXBUF_SIZE - 1u;
    volatile uint8_t  _rbuf[CW_RXBUF_SIZE];
    volatile uint16_t _head;      /* written by the ISR only   */
    volatile uint16_t _tail;      /* written by the reader only */
};

/* Instance switch from the "UARTx" menus (boards.txt -> -DCW_HAS_UARTx).
   The names carry the HAS_ prefix because CW_UART1..3 are the SPL register
   base macros. */
#ifndef CW_HAS_UART1
#define CW_HAS_UART1 1
#endif
#ifndef CW_HAS_UART2
#define CW_HAS_UART2 0
#endif
#ifndef CW_HAS_UART3
#define CW_HAS_UART3 1
#endif

#if CW_HAS_UART1
extern UARTClass Serial1;
#endif
#if CW_HAS_UART2
extern UARTClass Serial2;
#endif
#if CW_HAS_UART3
extern UARTClass Serial3;
#if !defined(ARDUINO_SERIAL_BACKEND_RTT)
extern UARTClass &Serial;        /* the Arduino default UART = UART3         */
#endif
#endif
