/*
  UARTClass.cpp — UART1 / UART2 / UART3 HardwareSerial on any routable pad.

  Receive is interrupt driven into the instance's ring buffer, transmit is
  polled.  The pins come from the PinMux table (core/PinMux.h): every pad
  the datasheet lists for the instance's TXD/RXD signal is accepted by
  setPins(); begin() configures the GPIO mode and the AF number.  So the
  crystal pads PF00/PF01 (HSE) and PC14/PC15 (LSE) are ordinary UART pads
  on a board without a crystal.
*/

#include "UARTClass.h"

/* ------------------------------------------------------------------ */
/* instance descriptors (one per UART).  CW_UARTx is a SPL pointer
 * macro, so these are const in .rodata, not constexpr.           */
/* ------------------------------------------------------------------ */
static const UartDef kUart1 = {
    CW_UART1, CW_PERIPH_UART1, UART1_IRQn,
    cw::PinFunction::UART1_RXD, cw::PinFunction::UART1_TXD,
    PIN_SERIAL1_RX, PIN_SERIAL1_TX,
};
static const UartDef kUart2 = {
    CW_UART2, CW_PERIPH_UART2, UART2_IRQn,
    cw::PinFunction::UART2_RXD, cw::PinFunction::UART2_TXD,
    PIN_SERIAL2_RX, PIN_SERIAL2_TX,
};
static const UartDef kUart3 = {
    CW_UART3, CW_PERIPH_UART3, UART3_IRQn,
    cw::PinFunction::UART3_RXD, cw::PinFunction::UART3_TXD,
    PIN_SERIAL3_RX, PIN_SERIAL3_TX,
};

/* Compile-time check that the default pins really carry the signal. */
static_assert(cw::canRoute(PIN_SERIAL1_RX, cw::PinFunction::UART1_RXD), "UART1 default RX pin");
static_assert(cw::canRoute(PIN_SERIAL1_TX, cw::PinFunction::UART1_TXD), "UART1 default TX pin");
static_assert(cw::canRoute(PIN_SERIAL2_RX, cw::PinFunction::UART2_RXD), "UART2 default RX pin");
static_assert(cw::canRoute(PIN_SERIAL2_TX, cw::PinFunction::UART2_TXD), "UART2 default TX pin");
static_assert(cw::canRoute(PIN_SERIAL3_RX, cw::PinFunction::UART3_RXD), "UART3 default RX pin");
static_assert(cw::canRoute(PIN_SERIAL3_TX, cw::PinFunction::UART3_TXD), "UART3 default TX pin");

/* ------------------------------------------------------------------ */
/* instances — only those switched on in the "UARTx" menu exist          */
/* ------------------------------------------------------------------ */
#if CW_HAS_UART1
UARTClass Serial1(kUart1);
#endif
#if CW_HAS_UART2
UARTClass Serial2(kUart2);
#endif
#if CW_HAS_UART3
UARTClass Serial3(kUart3);
#if !defined(ARDUINO_SERIAL_BACKEND_RTT)
UARTClass &Serial = Serial3;
#endif
#endif

UARTClass::UARTClass(const UartDef &def)
    : _def(def), _rx(def.rxDefault), _tx(def.txDefault), _rxOn(0xFFu), _txOn(0xFFu),
      _begun(false), _head(0), _tail(0)
{
}

bool UARTClass::pinFree(uint8_t pin) const
{
    return !cw::pinOwnedByOscillator(pin);
}

bool UARTClass::setPins(uint8_t rx, uint8_t tx)
{
    if (!cw::canRoute(rx, _def.rxFunc) || !cw::canRoute(tx, _def.txFunc) ||
        !pinFree(rx) || !pinFree(tx)) {
        return false;
    }
    _rx = rx;
    _tx = tx;
    return true;
}

bool UARTClass::setRx(uint8_t rx)
{
    if (!cw::canRoute(rx, _def.rxFunc) || !pinFree(rx)) {
        return false;
    }
    _rx = rx;
    return true;
}

bool UARTClass::setTx(uint8_t tx)
{
    if (!cw::canRoute(tx, _def.txFunc) || !pinFree(tx)) {
        return false;
    }
    _tx = tx;
    return true;
}

void UARTClass::begin(unsigned long baudrate)
{
    begin(baudrate, SERIAL_8N1);
}

void UARTClass::begin(unsigned long baudrate, uint16_t config)
{
    UART_TypeDef *r = _def.reg;
    UartConfig b;
    uint32_t stop, parityEn, parityOdd;

    /* UCLK = PCLK: the clock object owns PCLK and computes the BRRI/BRRF
       pair with the smallest baud error (16x oversampling) */
    b = Clock.uartConfig((uint32_t)baudrate);

    Clock.enable(_def.periph);

    /* route the pads through PinMux (GPIO mode + AF number); the pads of a
       previous begin() are released first, otherwise they keep feeding the
       receiver (see cw::detachPin()) */
    cw::attachPinTracked(_txOn, _tx, _def.txFunc, GPIO_MODE_OUTPUT_PP);
    cw::attachPinTracked(_rxOn, _rx, _def.rxFunc, GPIO_MODE_INPUT_PULLUP);

    switch (config & SERIAL_STOP_BIT_MASK) {
        case SERIAL_STOP_BIT_2:   stop = 1u; break;
        case SERIAL_STOP_BIT_1_5: stop = 2u; break;
        default:                  stop = 0u; break;
    }

    switch (config & SERIAL_PARITY_MASK) {
        case SERIAL_PARITY_EVEN: parityOdd = 0u; parityEn = 1u; break;
        case SERIAL_PARITY_ODD:  parityOdd = 1u; parityEn = 1u; break;
        default:                 parityOdd = 0u; parityEn = 0u; break;
    }

    /* CR1: source = PCLK, 16x oversampling, start = falling edge,
       TX+RX on, 8 data bits (+parity bit when enabled). */
    r->CR1_f.SOURCE   = 1u;
    r->CR1_f.OVER     = 0u;
    r->CR1_f.START    = 0u;
    r->CR1_f.STOP     = stop;
    r->CR1_f.PARITY   = parityOdd;
    r->CR1_f.PARITYEN = parityEn;
    r->CR1_f.CHLEN    = parityEn;
    r->CR1_f.RXEN     = 1u;
    r->CR1_f.TXEN     = 1u;

    /* No hardware flow control. */
    r->CR2_f.RTSEN = 0u;
    r->CR2_f.CTSEN = 0u;

    r->BRRI = b.brrInt;
    r->BRRF = b.brrFrac;

    _head = _tail = 0;
    r->ICR = 0u;               /* ICR is write-0-to-clear: clear every flag */
    r->IER_f.RC = 1u;
    NVIC_EnableIRQ(_def.irq);

    _begun = true;
}

/* Reset exactly one UART through its APB reset bit (SYSCTRL->APBRST1).
 * The old path used the SPL's per-instance UARTn_DeInit() helpers because
 * UART_DeInit() itself tested CW_UART2 twice and therefore reset both UART2
 * and UART3.  Writing the reset bit directly keeps that fix and drops the
 * per-instance SPL entry points. */
void UARTClass::end()
{
    /* let the byte in the shifter finish — a reset mid-frame leaves the
       TXBUSY flag set until the UART is re-initialised */
    txWait();
    _def.reg->IER = 0u;
    NVIC_DisableIRQ(_def.irq);
    Clock.reset(_def.periph);
    cw::detachPinTracked(_rxOn, _def.rxFunc);
    cw::detachPinTracked(_txOn, _def.txFunc);
    _begun = false;
}

int UARTClass::available(void)
{
    return (int)((_head - _tail) & kBufMask);
}

/* TX is a single register in this UART: one byte fits unless the shifter
   is still busy.  write() blocks, so 0/1 is the honest answer. */
int UARTClass::availableForWrite(void)
{
    return (_def.reg->ISR & UART_FLAG_TXBUSY) ? 0 : 1;
}

int UARTClass::peek(void)
{
    if (_head == _tail) {
        return -1;
    }
    return _rbuf[_tail];
}

int UARTClass::read(void)
{
    if (_head == _tail) {
        return -1;
    }
    uint8_t c = _rbuf[_tail];
    _tail = (uint16_t)((_tail + 1u) & kBufMask);
    return (int)c;
}

/* Wait until the transmit shifter is idle.  Polled directly: the SPL's
   IS_UART_FLAG() range check rejects UART_FLAG_TXBUSY (bit 14). */
void UARTClass::txWait(void)
{
    while ((_def.reg->ISR & UART_FLAG_TXBUSY) != 0u) {
    }
}

void UARTClass::flush(void)
{
    txWait();
}

size_t UARTClass::write(uint8_t c)
{
    /* Wait for the shifter before overwriting TDR, otherwise consecutive
       bytes are lost. */
    txWait();
    _def.reg->TDR = (uint32_t)c;
    return 1;
}

UARTClass::operator bool()
{
    return _begun;
}

void UARTClass::irq()
{
    UART_TypeDef *r = _def.reg;

    if (r->ISR_f.RC) {
        uint16_t d    = (uint16_t)r->RDR;
        uint16_t next = (uint16_t)((_head + 1u) & kBufMask);
        if (next != _tail) {             /* full: drop the byte */
            _rbuf[_head] = (uint8_t)(d & 0xFFu);
            _head = next;
        }
    }
    /* ICR is write-0-to-clear (the SPL does REGBITS_CLR(ICR, flag)): writing a
       1 to a bit keeps it pending, which is why the old write-1 sequence left
       RC set and the handler re-entered for ever. */
    r->ICR = ~(uint32_t)(UART_ISR_RC_Msk | UART_ISR_ORE_Msk);
}

/* ------------------------------------------------------------------ */
/* interrupt stubs — one per enabled instance                            */
/* ------------------------------------------------------------------ */
#if CW_HAS_UART1
extern "C" void UART1_IRQHandler(void) { Serial1.irq(); }
#endif
#if CW_HAS_UART2
extern "C" void UART2_IRQHandler(void) { Serial2.irq(); }
#endif
#if CW_HAS_UART3
extern "C" void UART3_IRQHandler(void) { Serial3.irq(); }
#endif

/* ------------------------------------------------------------------ */
/* serialEventRun() — weak hook called from main() after loop()         */
void serialEvent(void) __attribute__((weak));
namespace arduino {
void serialEventRun(void) __attribute__((weak));
void serialEventRun(void)
{
    if (serialEvent) {
        serialEvent();
    }
}
}
