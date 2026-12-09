/*
  SPISlave.cpp — SPI slave engine for the CW32L012x8 Arduino core.
  Pure register access (no SPL sources are compiled into this core).

  Slave mode, 8-bit, software NSS with the internal level held low:
      CR1 = MSTR=0, SSM=1, CPOL/CPHA from mode, WIDTH=7, MODE=0 (full duplex)
      SSI = 0        -> peripheral permanently selected, no CS pad needed
  The two ISRs feed a transmit ring into DR and drain DR into a receive ring.
*/

#include "SPISlave.h"

/* ------------------------------------------------------------------ */
/* instances                                                           */
/* ------------------------------------------------------------------ */
#if CW_HAS_SPI1
static const SpiSlaveDef kSlave1 = {
    CW_SPI1, CW_PERIPH_SPI1,
    cw::PinFunction::SPI1_SCK, cw::PinFunction::SPI1_MISO, cw::PinFunction::SPI1_MOSI,
    PA05, PA06, PA07, SPI1_IRQn,
};
SPISlaveClass SPISlave1(kSlave1);
#endif

#if CW_HAS_SPI2
static const SpiSlaveDef kSlave2 = {
    CW_SPI2, CW_PERIPH_SPI2,
    cw::PinFunction::SPI2_SCK, cw::PinFunction::SPI2_MISO, cw::PinFunction::SPI2_MOSI,
    PB13, PB14, PB15, SPI23_IRQn,
};
SPISlaveClass SPISlave2(kSlave2);
#endif

#if CW_HAS_SPI3
static const SpiSlaveDef kSlave3 = {
    CW_SPI3, CW_PERIPH_SPI3,
    cw::PinFunction::SPI3_SCK, cw::PinFunction::SPI3_MISO, cw::PinFunction::SPI3_MOSI,
    PA09, PA10, PA11, SPI23_IRQn,
};
SPISlaveClass SPISlave3(kSlave3);
#endif

/* ------------------------------------------------------------------ */
/* vectors: one for SPI1, one shared by SPI2 and SPI3                  */
/* ------------------------------------------------------------------ */
extern "C" void SPI1_IRQHandler(void)
{
#if CW_HAS_SPI1
    SPISlave1.isr();
#endif
}

extern "C" void SPI23_IRQHandler(void)
{
#if CW_HAS_SPI2
    if (SPISlave2.isEnabled()) {
        SPISlave2.isr();
        return;
    }
#endif
#if CW_HAS_SPI3
    if (SPISlave3.isEnabled()) {
        SPISlave3.isr();
    }
#endif
}

/* ------------------------------------------------------------------ */
/* SPISlaveClass                                                       */
/* ------------------------------------------------------------------ */
SPISlaveClass::SPISlaveClass(const SpiSlaveDef &def)
    : _def(def), _sck(def.sckPin), _mosi(def.mosiPin), _miso(def.misoPin),
      _sckOn(0xFFu), _mosiOn(0xFFu), _misoOn(0xFFu),
      _mode(SPI_MODE0), _begun(false),
      _rxHead(0), _rxTail(0), _txHead(0), _txTail(0),
      _rxCount(0), _overflow(false), _cb(nullptr)
{
}

bool SPISlaveClass::setPins(uint8_t sck, uint8_t mosi, uint8_t miso)
{
    if (!cw::canRoute(sck, _def.sckFunc) || !cw::canRoute(mosi, _def.mosiFunc) ||
        !cw::canRoute(miso, _def.misoFunc)) {
        return false;
    }
    if (cw::pinOwnedByOscillator(sck) || cw::pinOwnedByOscillator(mosi) ||
        cw::pinOwnedByOscillator(miso)) {
        return false;
    }
    _sck = sck;
    _mosi = mosi;
    _miso = miso;
    return true;
}

bool SPISlaveClass::begin(uint8_t mode)
{
    return begin(_sck, _mosi, _miso, mode);
}

bool SPISlaveClass::begin(uint8_t sck, uint8_t mosi, uint8_t miso, uint8_t mode)
{
    if (!setPins(sck, mosi, miso)) {
        return false;
    }

    Clock.enable(CW_PERIPH_GPIOA);
    Clock.enable(CW_PERIPH_GPIOB);
    Clock.enable(CW_PERIPH_GPIOC);
    Clock.enable(CW_PERIPH_GPIOF);
    Clock.enable(_def.periph);

    /* SCK / MOSI are inputs to the slave; pull-ups keep an unconnected bus
       from floating into random clock edges.  MISO is driven by the
       peripheral, so it needs the alternate-function push-pull mode. */
    cw::attachPinTracked(_sckOn,  _sck,  _def.sckFunc,  GPIO_MODE_INPUT_PULLUP);
    cw::attachPinTracked(_mosiOn, _mosi, _def.mosiFunc, GPIO_MODE_INPUT_PULLUP);
    cw::attachPinTracked(_misoOn, _miso, _def.misoFunc, GPIO_MODE_OUTPUT_PP);

    apply(mode);

    /* clear the rings: a re-begin() starts from a clean slate */
    clear();
    _rxCount = 0;
    _overflow = false;
    _begun = true;
    return true;
}

void SPISlaveClass::apply(uint8_t mode)
{
    SPI_TypeDef *r = _def.reg;
    uint32_t cr1;

    r->CR2_f.EN = 0u;
    r->CR1 = 0u;

    cr1 = (7u << SPI_CR1_WIDTH_Pos);        /* 8 data bits, full duplex  */
    cr1 |= SPI_CR1_SSM_Msk;                 /* software NSS              */
    if ((mode & 0x02u) != 0u) cr1 |= SPI_CR1_CPOL_Msk;
    if ((mode & 0x01u) != 0u) cr1 |= SPI_CR1_CPHA_Msk;
    /* MSTR stays 0, LSBF stays 0 (MSB first), BR is master-only */
    r->CR1 = cr1;

    /* SSM = 1 while SSI = 0: internal NSS low -> slave always selected */
    r->SSI = 0u;

    r->CR2_f.EN = 1u;

    /* RXNE always on; TXE is switched on by write() when data is queued
       (an empty TX queue would otherwise interrupt forever). */
    r->IER = SPI_IT_RXNE;
    NVIC_EnableIRQ((IRQn_Type)_def.irqn);
}

void SPISlaveClass::end()
{
    _def.reg->CR2_f.EN = 0u;
    _def.reg->IER = 0u;
    NVIC_DisableIRQ((IRQn_Type)_def.irqn);
    cw::detachPinTracked(_sckOn,  _def.sckFunc);
    cw::detachPinTracked(_mosiOn, _def.mosiFunc);
    cw::detachPinTracked(_misoOn, _def.misoFunc);
    _begun = false;
}

bool SPISlaveClass::isEnabled() const
{
    return _begun && ((_def.reg->CR2 & SPI_CR2_EN_Msk) != 0u);
}

/* ------------------------------------------------------------------ */
/* interrupt engine                                                    */
/* ------------------------------------------------------------------ */
void SPISlaveClass::isr()
{
    SPI_TypeDef *r = _def.reg;
    uint32_t sr = r->ISR;

    if ((sr & SPI_ISR_RXNE_Msk) != 0u) {
        uint8_t v = (uint8_t)r->DR;         /* reading DR clears RXNE */
        uint8_t next = (uint8_t)((_rxHead + 1u) % kSize);
        if (next != _rxTail) {
            _rxBuf[_rxHead] = v;
            _rxHead = next;
        } else {
            _overflow = true;               /* keep the newest byte dropped */
        }
        _rxCount++;
        if (_cb) _cb();
    }

    if ((sr & SPI_ISR_TXE_Msk) != 0u) {
        if (_txTail != _txHead) {
            r->DR = (uint32_t)_txBuf[_txTail];
            _txTail = (uint8_t)((_txTail + 1u) % kSize);
        }
        if (_txTail == _txHead) {
            /* Nothing left: stop feeding DR.  Do *not* preload a filler byte
               here — it would sit in the buffer and shift the next burst by
               one position (the queue would be loaded behind it).  An empty
               DR simply sends 0x00 if the master clocks extra bytes. */
            r->IER &= ~SPI_IT_TXE;
        }
    }

    /* clear the error latches so the peripheral keeps running */
    if ((sr & (SPI_ISR_OV_Msk | SPI_ISR_MODF_Msk | SPI_ISR_SSERR_Msk)) != 0u) {
        r->ICR = SPI_ISR_OV_Msk | SPI_ISR_MODF_Msk | SPI_ISR_SSERR_Msk;
        if ((sr & SPI_ISR_OV_Msk) != 0u) _overflow = true;
    }
}

/* ------------------------------------------------------------------ */
/* sketch API                                                          */
/* ------------------------------------------------------------------ */
int SPISlaveClass::available()
{
    return (int)((_rxHead - _rxTail) % kSize);
}

int SPISlaveClass::peek()
{
    if (_rxHead == _rxTail) return -1;
    return (int)_rxBuf[_rxTail];
}

int SPISlaveClass::read()
{
    if (_rxHead == _rxTail) return -1;
    uint8_t v = _rxBuf[_rxTail];
    _rxTail = (uint8_t)((_rxTail + 1u) % kSize);
    return (int)v;
}

int SPISlaveClass::freeSpace()
{
    return (int)(kSize - 1u - ((_txHead - _txTail) % kSize));
}

size_t SPISlaveClass::write(const uint8_t *buf, size_t len)
{
    size_t n = 0;
    while (n < len && freeSpace() > 0) {
        _txBuf[_txHead] = buf[n++];
        _txHead = (uint8_t)((_txHead + 1u) % kSize);
    }
    if (n > 0) {
        _def.reg->IER |= SPI_IT_TXE;        /* let the ISR start feeding DR */
    }
    return n;
}

void SPISlaveClass::clear()
{
    _rxTail = _rxHead;
    _txTail = _txHead;
    _def.reg->IER &= ~SPI_IT_TXE;
}
