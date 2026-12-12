/*
  SPI.cpp — SPI master (SPI1/SPI2/SPI3) for the CW32L012x8 Arduino core.
  All peripheral configuration goes through the CW32L012 SPL.

  Pin routing goes through the core's PinMux table (PinMux.h), so every
  pad the datasheet lists for SCK / MISO / MOSI of an instance is usable —
  see SPI.h for the remap calls.
*/

#include "SPI.h"
#include "DMA.h"

/* SPI_DMAReq_Tx from the SPL header is bit 2 of CR2.  The SPL translation unit
   for SPI is not part of this core's build (the driver talks to the registers
   directly), so the bit is named here instead of calling SPI_DMACmd(). */
#define SPI_CR2_TXDMAEN  ((uint32_t)0x00000004u)

/* ------------------------------------------------------------------ */
/* instance descriptors (one per SPI).  CW_SPIx is a SPL pointer macro,
 * so these are const in .rodata, not constexpr.                        */
/* ------------------------------------------------------------------ */
static const SpiDef kSpi1 = {
    CW_SPI1, CW_PERIPH_SPI1,
    cw::PinFunction::SPI1_SCK, cw::PinFunction::SPI1_MISO, cw::PinFunction::SPI1_MOSI,
    PIN_SPI_SCK, PIN_SPI_MISO, PIN_SPI_MOSI,
    (uint8_t)7,     /* DMAClass::SPI1_TX */
};
static const SpiDef kSpi2 = {
    CW_SPI2, CW_PERIPH_SPI2,
    cw::PinFunction::SPI2_SCK, cw::PinFunction::SPI2_MISO, cw::PinFunction::SPI2_MOSI,
    PIN_SPI2_SCK, PIN_SPI2_MISO, PIN_SPI2_MOSI,
    (uint8_t)9,     /* DMAClass::SPI2_TX */
};
static const SpiDef kSpi3 = {
    CW_SPI3, CW_PERIPH_SPI3,
    cw::PinFunction::SPI3_SCK, cw::PinFunction::SPI3_MISO, cw::PinFunction::SPI3_MOSI,
    PIN_SPI3_SCK, PIN_SPI3_MISO, PIN_SPI3_MOSI,
    (uint8_t)11,    /* DMAClass::SPI3_TX */
};

/* Compile-time check that the default pins really carry the signal. */
static_assert(cw::canRoute(PIN_SPI_SCK, cw::PinFunction::SPI1_SCK),  "SPI1 default SCK");
static_assert(cw::canRoute(PIN_SPI_MISO, cw::PinFunction::SPI1_MISO), "SPI1 default MISO");
static_assert(cw::canRoute(PIN_SPI_MOSI, cw::PinFunction::SPI1_MOSI), "SPI1 default MOSI");
static_assert(cw::canRoute(PIN_SPI2_SCK, cw::PinFunction::SPI2_SCK),  "SPI2 default SCK");
static_assert(cw::canRoute(PIN_SPI2_MISO, cw::PinFunction::SPI2_MISO), "SPI2 default MISO");
static_assert(cw::canRoute(PIN_SPI2_MOSI, cw::PinFunction::SPI2_MOSI), "SPI2 default MOSI");
static_assert(cw::canRoute(PIN_SPI3_SCK, cw::PinFunction::SPI3_SCK),  "SPI3 default SCK");
static_assert(cw::canRoute(PIN_SPI3_MISO, cw::PinFunction::SPI3_MISO), "SPI3 default MISO");
static_assert(cw::canRoute(PIN_SPI3_MOSI, cw::PinFunction::SPI3_MOSI), "SPI3 default MOSI");

/* ------------------------------------------------------------------ */
/* instances — only those switched on in the "SPIx" menu exist          */
/* ------------------------------------------------------------------ */
#if CW_HAS_SPI1
SPIClass SPI(kSpi1);
#endif
#if CW_HAS_SPI2
SPIClass SPI2(kSpi2);
#endif
#if CW_HAS_SPI3
SPIClass SPI3(kSpi3);
#endif

SPIClass::SPIClass(const SpiDef &def)
    : _def(def), _sck(def.sckDefault), _miso(def.misoDefault), _mosi(def.mosiDefault),
      _sckOn(0xFFu), _misoOn(0xFFu), _mosiOn(0xFFu),
      _clock(4000000u), _order(MSBFIRST), _mode(SPI_MODE0), _begun(false),
      _dmaBusy(false)
{
}

bool SPIClass::route(uint8_t pin, cw::PinFunction f)
{
    return cw::canRoute(pin, f) && !cw::pinOwnedByOscillator(pin);
}

bool SPIClass::setPins(uint8_t sck, uint8_t miso, uint8_t mosi)
{
    if (!route(sck, _def.sckFunc) || !route(miso, _def.misoFunc) ||
        !route(mosi, _def.mosiFunc)) {
        return false;
    }
    _sck  = sck;
    _miso = miso;
    _mosi = mosi;
    return true;
}

bool SPIClass::setSCK(uint8_t pin)
{
    if (!route(pin, _def.sckFunc)) {
        return false;
    }
    _sck = pin;
    return true;
}

bool SPIClass::setMISO(uint8_t pin)
{
    if (!route(pin, _def.misoFunc)) {
        return false;
    }
    _miso = pin;
    return true;
}

bool SPIClass::setMOSI(uint8_t pin)
{
    if (!route(pin, _def.mosiFunc)) {
        return false;
    }
    _mosi = pin;
    return true;
}

void SPIClass::configurePins()
{
    Clock.enable(CW_PERIPH_GPIOA);
    Clock.enable(CW_PERIPH_GPIOB);
    Clock.enable(CW_PERIPH_GPIOC);
    Clock.enable(CW_PERIPH_GPIOF);

    /* weak pull-up on MISO keeps the idle bus state high (0xFF) when no
       device drives it, instead of a floating pin reading random levels;
       SCK / MOSI are push-pull outputs.  PinMux writes the AF number; the
       pads of a previous begin() are released first (cw::detachPin()). */
    cw::attachPinTracked(_sckOn,  _sck,  _def.sckFunc,  GPIO_MODE_OUTPUT_PP);
    cw::attachPinTracked(_mosiOn, _mosi, _def.mosiFunc, GPIO_MODE_OUTPUT_PP);
    cw::attachPinTracked(_misoOn, _miso, _def.misoFunc, GPIO_MODE_INPUT_PULLUP);
}

void SPIClass::applySettings()
{
    SPI_TypeDef *r = _def.reg;
    /* SCK = PCLK / (2 * (n + 1)); the clock object owns PCLK and picks the
       fastest prescaler that does not exceed the request (SCK max 24 MHz) */
    SpiConfig c = Clock.spiConfig(_clock);
    uint32_t n = c.prescalerCode;
    uint32_t cr1;

    /* Master, 8-bit, software NSS, full duplex (MODE = 0).  All field
       positions/masks come straight from cw32l012.h. */
    cr1 = r->CR1 & ~(SPI_CR1_MODE_Msk | SPI_CR1_WIDTH_Msk | SPI_CR1_SSM_Msk |
                     SPI_CR1_SMP_Msk | SPI_CR1_LSBF_Msk | SPI_CR1_BR_Msk |
                     SPI_CR1_MSTR_Msk | SPI_CR1_CPOL_Msk | SPI_CR1_CPHA_Msk);
    cr1 |= SPI_CR1_MSTR_Msk | SPI_CR1_SSM_Msk |
           (7u << SPI_CR1_WIDTH_Pos) |              /* 8 data bits        */
           ((n & 0x7Fu) << SPI_CR1_BR_Pos);
    if ((_mode & 0x02u) != 0u) cr1 |= SPI_CR1_CPOL_Msk;
    if ((_mode & 0x01u) != 0u) cr1 |= SPI_CR1_CPHA_Msk;
    if (_order == LSBFIRST)    cr1 |= SPI_CR1_LSBF_Msk;
    /* sample-delay compensation is for fast SCK */
    if (n < 3u)                cr1 |= SPI_CR1_SMP_Msk;

    r->CR2_f.EN = 0u;
    r->CR1 = cr1;
    r->CR2_f.EN = 1u;
}

void SPIClass::begin()
{
    Clock.enable(_def.periph);

    configurePins();
    applySettings();
    _begun = true;
}

void SPIClass::end()
{
    _def.reg->CR2_f.EN = 0u;
    cw::detachPinTracked(_sckOn, _def.sckFunc);
    cw::detachPinTracked(_mosiOn, _def.mosiFunc);
    cw::detachPinTracked(_misoOn, _def.misoFunc);
    _begun = false;
}

void SPIClass::beginTransaction(const SPISettings &settings)
{
    _clock  = settings.clockFreq;
    _order  = settings.order;
    _mode  = settings.mode;
    if (!_begun) {
        begin();
    } else {
        applySettings();
    }
}

void SPIClass::endTransaction()
{
    /* nothing buffered outside the controller */
}

/* One full-duplex byte: wait for TX empty, write DR, wait for RX not empty,
   read DR.  Same handshake the SPL's SPI_TransmitReceive() used. */
static uint16_t spi_xfer(SPI_TypeDef *r, uint16_t data)
{
    while ((r->ISR & SPI_ISR_TXE_Msk) == 0u) {
    }
    r->DR = (uint32_t)data;
    while ((r->ISR & SPI_ISR_RXNE_Msk) == 0u) {
    }
    return (uint16_t)r->DR;
}

uint8_t SPIClass::transfer(uint8_t data)
{
    return (uint8_t)spi_xfer(_def.reg, (uint16_t)data);
}

uint16_t SPIClass::transfer16(uint16_t data)
{
    SPI_TypeDef *r = _def.reg;
    uint16_t out;

    r->CR1 = (r->CR1 & ~SPI_CR1_WIDTH_Msk) | (15u << SPI_CR1_WIDTH_Pos);
    out = spi_xfer(r, data);
    r->CR1 = (r->CR1 & ~SPI_CR1_WIDTH_Msk) | (7u << SPI_CR1_WIDTH_Pos);
    return out;
}

void SPIClass::transfer(void *buf, size_t count)
{
    uint8_t *p = (uint8_t *)buf;
    for (size_t i = 0; i < count; i++) {
        p[i] = (uint8_t)spi_xfer(_def.reg, (uint16_t)p[i]);
    }
}

/* Transmit-only burst.  The byte-wise handshake above waits for the echo of
   every byte before queueing the next one, so the bus idles for roughly a
   byte time between bytes and a display stream runs at about half the SCK
   rate.  When the caller does not want the received data - a display, an SD
   card, a DAC - the shift register can be refilled the moment TXE comes up
   and the echo simply drained, which keeps SCK busy continuously. */
void SPIClass::write(uint8_t data)
{
    write(&data, 1);
}

void SPIClass::write(const void *buf, size_t count)
{
    const uint8_t *p = (const uint8_t *)buf;
    SPI_TypeDef   *r = _def.reg;

    for (size_t i = 0; i < count; i++) {
        while ((r->ISR & SPI_ISR_TXE_Msk) == 0u) {
        }
        r->DR = (uint32_t)p[i];
        /* keep the RX side empty so a long burst never latches OV */
        if ((r->ISR & SPI_ISR_RXNE_Msk) != 0u) {
            (void)r->DR;
        }
    }
    while ((r->ISR & SPI_ISR_BUSY_Msk) != 0u) {
    }
    if ((r->ISR & SPI_ISR_RXNE_Msk) != 0u) {
        (void)r->DR;
    }
}

void SPIClass::setBitOrder(uint8_t order)
{
    _order = order;
    if (_begun) {
        applySettings();
    }
}

void SPIClass::setDataMode(uint8_t mode)
{
    _mode = mode;
    if (_begun) {
        applySettings();
    }
}

void SPIClass::setClockDivider(uint8_t div)
{
    /* legacy API: "divider relative to the system clock" — take the running
       PCLK from the clock object, not the compile-time F_CPU, so the result
       stays right after a run-time Clock.setConfig()                   */
    _clock = Clock.pclkHz() / (uint32_t)div;
    if (_begun) {
        applySettings();
    }
}

/* ------------------------------------------------------------------ */
/* DMA transmit                                                        */
/*                                                                    */
/* The display path is write-only and long: one band is two kilobytes */
/* of pure shifting and the CPU has nothing useful to do while it     */
/* drains.  writeDma() arms the channel and returns, so the renderer  */
/* can fill the other band buffer while this one is still moving.     */
/* ------------------------------------------------------------------ */
bool SPIClass::writeDma(const void *buf, size_t count)
{
    if (!buf || count == 0 || count > 0xFFFFu) return false;

    SPI_TypeDef *r = _def.reg;
    while (r->ISR_f.BUSY) { }                  /* never stack two bursts */

    r->CR2 |= SPI_CR2_TXDMAEN;                  /* SPI_DMAReq_Tx: bit 2 of CR2 */
    if (!DMA.start(DMAClass::CH1, buf, (void *)&r->DR, (uint32_t)count,
                   1, true, false, (int8_t)_def.dmaTxSrc)) {
        r->CR2 &= ~SPI_CR2_TXDMAEN;
        return false;
    }
    _dmaBusy = true;
    return true;
}

/* busy until the channel has moved its last byte AND the shifter has pushed it
   out; checking BUSY as well keeps CS# from falling in the middle of a frame */
bool SPIClass::dmaBusy()
{
    if (!_dmaBusy) return false;
    if (DMA.busy(DMAClass::CH1)) return true;
    if (_def.reg->ISR_f.BUSY) return true;
    return false;
}

void SPIClass::dmaWait()
{
    if (!_dmaBusy) return;

    while (dmaBusy()) { }

    SPI_TypeDef *r = _def.reg;
    r->CR2 &= ~SPI_CR2_TXDMAEN;
    (void)DMA.done(DMAClass::CH1);
    while (r->ISR_f.RXNE) (void)r->DR;          /* drop the echo of this burst */
    r->ICR_f.OV = 1u;                           /* and any overflow it latched */
    _dmaBusy = false;
}
