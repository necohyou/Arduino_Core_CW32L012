/*
  Wire.cpp — TWI / I2C master + slave for the CW32L012x8 Arduino core.

  The transport is the register-level LPI2C engine in WireI2c.cpp (only
  cw32l012.h, no SPL driver): master transfers are polled, slave mode runs
  from the real I2C interrupt through TwoWire::handleSlaveIrq().

  Pin routing goes through the core's PinMux table (core/PinMux.h): every
  pad the datasheet lists for I2Cx_SCL / I2Cx_SDA is usable, see Wire.h.
*/

#include "Wire.h"
#include "WireI2c.h"

/* Chip-level interrupt entries (startup_cw32l012.S).  One per enabled
   instance; a name missing here falls through to Default_Handler and the
   core hangs the moment a slave matches its address. */
#if CW_HAS_I2C1
extern "C" void I2C1_IRQHandler(void) { Wire.handleSlaveIrq(); }
#endif
#if CW_HAS_I2C2
extern "C" void I2C2_IRQHandler(void) { Wire1.handleSlaveIrq(); }
#endif

/* ------------------------------------------------------------------ */
/* instance descriptors (one per I2C).                                  */
/* ------------------------------------------------------------------ */
static const I2cDef kI2c1 = {
    CW_I2C1, CW_PERIPH_I2C1, I2C1_IRQn,
    cw::PinFunction::I2C1_SCL, cw::PinFunction::I2C1_SDA,
    PIN_WIRE_SCL, PIN_WIRE_SDA,
};
static const I2cDef kI2c2 = {
    CW_I2C2, CW_PERIPH_I2C2, I2C2_IRQn,
    cw::PinFunction::I2C2_SCL, cw::PinFunction::I2C2_SDA,
    PIN_WIRE1_SCL, PIN_WIRE1_SDA,
};

/* Compile-time check that the default pins really carry the signal. */
static_assert(cw::canRoute(PIN_WIRE_SCL, cw::PinFunction::I2C1_SCL), "I2C1 default SCL");
static_assert(cw::canRoute(PIN_WIRE_SDA, cw::PinFunction::I2C1_SDA), "I2C1 default SDA");
static_assert(cw::canRoute(PIN_WIRE1_SCL, cw::PinFunction::I2C2_SCL), "I2C2 default SCL");
static_assert(cw::canRoute(PIN_WIRE1_SDA, cw::PinFunction::I2C2_SDA), "I2C2 default SDA");

/* ------------------------------------------------------------------ */
/* instances — only those switched on in the "I2Cx" menu exist         */
/* ------------------------------------------------------------------ */
#if CW_HAS_I2C1
TwoWire Wire(kI2c1);
#endif
#if CW_HAS_I2C2
TwoWire Wire1(kI2c2);
#endif

TwoWire::TwoWire(const I2cDef &def)
    : _def(def), _i2c(def.reg), _scl(def.sclDefault), _sda(def.sdaDefault), _clock(100000u),
      _sclOn(0xFFu), _sdaOn(0xFFu),
      _txLen(0), _rxLen(0), _rxPos(0),
      _pendingWrite(false), _pendingAddr(0),
      _slaveMode(false), _slaveAddr(0),
      _slaveTxLen(0), _slaveTxPos(0), _slaveRxPos(0), _slaveReading(false),
      _onReceive(nullptr), _onRequest(nullptr)
{
}

bool TwoWire::route(uint8_t pin, cw::PinFunction f) const
{
    return cw::canRoute(pin, f) && !cw::pinOwnedByOscillator(pin);
}

bool TwoWire::setSCL(uint8_t scl)
{
    if (!route(scl, _def.sclFunc)) {
        return false;
    }
    _scl = scl;
    return true;
}

bool TwoWire::setSDA(uint8_t sda)
{
    if (!route(sda, _def.sdaFunc)) {
        return false;
    }
    _sda = sda;
    return true;
}

bool TwoWire::setPins(uint8_t scl, uint8_t sda)
{
    if (!route(scl, _def.sclFunc) || !route(sda, _def.sdaFunc)) {
        return false;
    }
    _scl = scl;
    _sda = sda;
    return true;
}

void TwoWire::configurePins()
{
    /* peripheral clock gating comes from the core's clock object */
    Clock.enable(CW_PERIPH_GPIOA);
    Clock.enable(CW_PERIPH_GPIOB);
    Clock.enable(CW_PERIPH_GPIOC);
    Clock.enable(CW_PERIPH_GPIOF);

    /* open-drain outputs routed through PinMux (GPIO mode + AF number);
       a weak internal pull-up helps when the board has none.  The pads of a
       previous begin() are released first: a pad that keeps the AF keeps
       feeding the peripheral input and the re-begun bus stays deaf. */
    if (cw::attachPinTracked(_sclOn, _scl, _def.sclFunc, GPIO_MODE_OUTPUT_OD)) {
        cw_gpio_port(digitalPinToPort(_scl))->PUR |= (uint32_t)cw_gpio_mask(_scl);
    }
    if (cw::attachPinTracked(_sdaOn, _sda, _def.sdaFunc, GPIO_MODE_OUTPUT_OD)) {
        cw_gpio_port(digitalPinToPort(_sda))->PUR |= (uint32_t)cw_gpio_mask(_sda);
    }
}

void TwoWire::reinitMaster()
{
    lpi2cMasterInit(_i2c, Clock.pclkHz(), _clock);
}

void TwoWire::recoverBus()
{
    lpi2cSoftReset(_i2c);
    reinitMaster();
}

void TwoWire::begin()
{
    Clock.enable(_def.periph);
    Clock.reset(_def.periph);

    configurePins();
    reinitMaster();

    _slaveMode   = false;
    _txLen = _rxLen = _rxPos = 0;
    _pendingWrite = false;
}

void TwoWire::begin(uint8_t address)
{
    Clock.enable(_def.periph);
    Clock.reset(_def.periph);

    configurePins();
    lpi2cSlaveInit(_i2c, address);

    _slaveMode = true;
    _slaveAddr = address;
    _slaveReading = false;
    _slaveTxLen = _slaveTxPos = _slaveRxPos = 0;
    _txLen = _rxLen = _rxPos = 0;

    NVIC_ClearPendingIRQ(_def.irq);
    NVIC_EnableIRQ(_def.irq);
}

void TwoWire::end()
{
    NVIC_DisableIRQ(_def.irq);
    lpi2cDeinit(_i2c);
    Clock.reset(_def.periph);
    Clock.disable(_def.periph);
    cw::detachPinTracked(_sclOn, _def.sclFunc);
    cw::detachPinTracked(_sdaOn, _def.sdaFunc);
    _slaveMode = false;
}

void TwoWire::setClock(uint32_t frequency)
{
    _clock = frequency;
    if (!_slaveMode) {
        lpi2cMasterInit(_i2c, Clock.pclkHz(), _clock);
    }
}

void TwoWire::beginTransmission(uint8_t address)
{
    _pendingAddr = address;
    _txLen = 0;
}

uint8_t TwoWire::mapStatus(uint8_t st)
{
    switch (st) {
    case kI2cOk:      return 0;
    case kI2cNack:    return 2;   /* NACK on address (or data) */
    case kI2cTimeout: return 5;
    default:          return 4;
    }
}

uint8_t TwoWire::endTransmission(bool stop)
{
    uint8_t st;

    if (_slaveMode) {
        return 4;
    }

    st = lpi2cWrite(_i2c, _pendingAddr, _txBuf, _txLen, stop);

    if (st != kI2cOk) {
        recoverBus();
        _txLen = 0;
        _pendingWrite = false;
        return mapStatus(st);
    }

    if (stop) {
        _txLen = 0;
        _pendingWrite = false;
    } else {
        /* hold the written bytes as "sub address" for a repeated-start read */
        _pendingWrite = true;
    }
    return 0;
}

uint8_t TwoWire::requestFrom(uint8_t address, uint8_t quantity, uint8_t stop)
{
    uint8_t st;
    size_t  n;

    _rxLen = _rxPos = 0;

    if (_slaveMode) {
        return 0;
    }
    if (quantity > BUFFER_LENGTH) {
        quantity = BUFFER_LENGTH;
    }
    if (quantity == 0) {
        return 0;
    }

    if (_pendingWrite && _pendingAddr == address && _txLen > 0 && _txLen <= 4) {
        /* write N register bytes (MSB first), repeated start, read */
        st = lpi2cWriteRead(_i2c, address, _txBuf, _txLen, _rxBuf, quantity, stop != 0);
        _txLen = 0;
        _pendingWrite = false;
    } else if (_pendingWrite && _pendingAddr == address) {
        /* more than 4 leading bytes: write phase then repeated-start read */
        st = lpi2cWrite(_i2c, address, _txBuf, _txLen, false);
        _txLen = 0;
        _pendingWrite = false;
        if (st == kI2cOk) {
            st = lpi2cRead(_i2c, address, _rxBuf, quantity, stop != 0);
        }
    } else {
        if (_pendingWrite) {
            /* pending bytes for another address: flush as plain write */
            endTransmission(true);
        }
        st = lpi2cRead(_i2c, address, _rxBuf, quantity, stop != 0);
    }

    if (st != kI2cOk) {
        recoverBus();
        return 0;
    }

    n = quantity;
    _rxLen = n;
    _rxPos = 0;
    return (uint8_t)n;
}

size_t TwoWire::write(uint8_t data)
{
    if (_txLen >= BUFFER_LENGTH) {
        return 0;
    }
    _txBuf[_txLen++] = data;
    return 1;
}

size_t TwoWire::write(const uint8_t *data, size_t quantity)
{
    size_t n = 0;
    while (n < quantity && write(data[n]) == 1) {
        n++;
    }
    return n;
}

int TwoWire::available(void)
{
    return (int)(_rxLen - _rxPos);
}

int TwoWire::read(void)
{
    if (_rxPos >= _rxLen) {
        return -1;
    }
    return (int)_rxBuf[_rxPos++];
}

int TwoWire::peek(void)
{
    if (_rxPos >= _rxLen) {
        return -1;
    }
    return (int)_rxBuf[_rxPos];
}

void TwoWire::flush(void)
{
    /* blocking driver: nothing buffered outside the controller */
}

void TwoWire::onReceive(void (*handler)(int))
{
    _onReceive = handler;
}

void TwoWire::onRequest(void (*handler)(void))
{
    _onRequest = handler;
}

/* ------------------------------------------------------------------ */
/* slave interrupt: address match, data phase, stop / repeated start    */
/* ------------------------------------------------------------------ */
void TwoWire::handleSlaveIrq()
{
    I2C_TypeDef *r = _i2c;
    uint32_t s = r->SISR;

    if (s & (I2C_SISR_BIT_Msk | I2C_SISR_FIFO_Msk)) {
        /* bus error: drop the flags, the master will stop or restart */
        r->SICR = ~(uint32_t)(I2C_SISR_BIT_Msk | I2C_SISR_FIFO_Msk);
    }

    if (s & (I2C_SISR_RESTART_Msk | I2C_SISR_STOP_Msk)) {
        /* SICR is write-0-to-clear, like the UART's ICR */
        r->SICR = ~(uint32_t)(I2C_SISR_RESTART_Msk | I2C_SISR_STOP_Msk);
        r->STAR = 0u;                        /* ACK the next byte again */

        if (!_slaveReading) {                /* a write phase just ended */
            _rxLen = _slaveRxPos;
            _rxPos = 0;
            if (_onReceive) {
                _onReceive((int)_rxLen);
            }
            _rxLen = 0;
        }
        _slaveReading = false;
    }

    if (s & I2C_SISR_ADDR_Msk) {
        uint32_t a = r->SASR;                /* reading SASR clears ADDR */
        _slaveReading = (a & 1u) != 0u;
        _slaveTxLen = 0;
        _slaveTxPos = 0;
        _slaveRxPos = 0;

        if (_slaveReading) {
            _txLen = 0;
            if (_onRequest) {
                _onRequest();
            }
            _slaveTxLen = _txLen;
        }
    }

    if (s & I2C_SISR_TXE_Msk) {
        r->STDR = (_slaveTxPos < _slaveTxLen)
                      ? (uint32_t)_txBuf[_slaveTxPos++]
                      : 0u;              /* nothing queued: send zeros */
    }

    if (s & I2C_SISR_RXNE_Msk) {
        uint8_t d = (uint8_t)r->SRDR;
        if (_slaveRxPos < BUFFER_LENGTH) {
            _rxBuf[_slaveRxPos++] = d;
        } else {
            r->STAR = I2C_STAR_TXNACK_Msk;   /* out of room: NACK the byte */
        }
    }
}
