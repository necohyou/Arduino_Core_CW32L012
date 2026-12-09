/*
  WireI2c.cpp — register-level LPI2C engine (master + slave setup).

  Replaces the SPL driver (mcu/src/cw32l012_lpi2c.c).  Master transfers are
  polled here; the slave data phase runs from TwoWire::handleSlaveIrq().

  Command encoding in MTDR.CMD: 0 = TX data, 1 = RX (DATA+1 bytes),
  2 = STOP, 4 = (repeated) START + address in DATA.
*/

#include "WireI2c.h"

#define I2C_CMD(x)   (((uint32_t)(x) & 0x7u) << I2C_MTDR_CMD_Pos)
#define I2C_ERR_MASK (I2C_MISR_NACK_Msk | I2C_MISR_ARBI_Msk | \
                      I2C_MISR_FIFO_Msk | I2C_MISR_PINLOW_Msk)

/* iterations of the polling loops before we call it a timeout: plenty at
   96 MHz even for a 100 kHz bus with a slow slave (clock stretching)     */
static const uint32_t kPollLimit = 2000000u;

static uint8_t i2cCheckError(I2C_TypeDef *r)
{
    uint32_t s = r->MISR;
    uint8_t  e = kI2cOk;

    if ((s & I2C_ERR_MASK) == 0u) {
        return kI2cOk;
    }
    if (s & I2C_MISR_NACK_Msk) {
        e = kI2cNack;
    } else {
        e = kI2cError;
    }
    /* MICR is write-0-to-clear (the SPL used REGBITS_CLR) */
    r->MICR = ~I2C_ERR_MASK;
    return e;
}

static uint8_t waitTxReady(I2C_TypeDef *r)
{
    for (uint32_t i = 0; i < kPollLimit; i++) {
        uint32_t s = r->MISR;
        if (s & I2C_ERR_MASK) {
            return i2cCheckError(r);
        }
        if (s & I2C_MISR_TXE_Msk) {
            return kI2cOk;
        }
    }
    return kI2cTimeout;
}

static uint8_t waitRxReady(I2C_TypeDef *r)
{
    for (uint32_t i = 0; i < kPollLimit; i++) {
        uint32_t s = r->MISR;
        if (s & I2C_ERR_MASK) {
            return i2cCheckError(r);
        }
        if (s & I2C_MISR_RXNE_Msk) {
            return kI2cOk;
        }
    }
    return kI2cTimeout;
}

static uint8_t sendStop(I2C_TypeDef *r)
{
    uint8_t st = waitTxReady(r);
    if (st != kI2cOk) {
        return st;
    }
    r->MTDR = I2C_CMD(0x2);

    for (uint32_t i = 0; i < kPollLimit; i++) {
        uint32_t s = r->MISR;
        if (s & I2C_ERR_MASK) {
            return i2cCheckError(r);
        }
        if ((s & I2C_MISR_STOP_Msk) && (s & I2C_MISR_TXE_Msk)) {
            r->MICR = ~I2C_MISR_STOP_Msk;
            return kI2cOk;
        }
    }
    return kI2cTimeout;
}

static uint8_t startAddr(I2C_TypeDef *r, uint8_t addr, uint32_t dir)
{
    uint8_t st = waitTxReady(r);
    if (st != kI2cOk) {
        return st;
    }
    r->MTDR = I2C_CMD(0x4) | ((uint32_t)addr << 1) | dir;
    return kI2cOk;
}

static uint8_t readBytes(I2C_TypeDef *r, uint8_t *buf, size_t n)
{
    uint8_t st = waitTxReady(r);
    if (st != kI2cOk) {
        return st;
    }
    r->MTDR = I2C_CMD(0x1) | (uint32_t)((n - 1u) & 0xFFu);

    for (size_t i = 0; i < n; i++) {
        st = waitRxReady(r);
        if (st != kI2cOk) {
            return st;
        }
        buf[i] = (uint8_t)r->MRDR;
    }
    return kI2cOk;
}

/* ------------------------------------------------------------------ */
/* master                                                              */
/* ------------------------------------------------------------------ */
void lpi2cSoftReset(I2C_TypeDef *r)
{
    r->MCR0 = I2C_MCR0_RESET_Msk;
    r->MCR0 = 0u;
    r->MIER = 0u;
}

/* Best prescale + cycle split for `baud` on a PCLK of `pclkHz`, then the
   clock-high / clock-low / setup-hold / data-valid fields derived from it.
   This is the same search the SPL performed: try prescale 1..128, keep the
   pair with the smallest rate error. */
static void i2cTimingFields(uint32_t pclkHz, uint32_t baud,
                            uint32_t *pre, uint32_t *hi, uint32_t *lo,
                            uint32_t *hold, uint32_t *dataVd)
{
    uint32_t divider = 1u, bestDivider = 1u, bestPre = 0u, bestCycle = 0u;
    uint32_t bestError = 0xFFFFFFFFu;
    const uint32_t filtScl = 0u;

    for (uint32_t prescale = 0u; prescale <= 7u; prescale++) {
        uint32_t cycleRaw = (10u * pclkHz / divider / baud + 5u) / 10u;
        uint32_t cycleSub = (2u + filtScl) / divider + 2u;
        if (cycleRaw <= cycleSub) {
            divider *= 2u;
            continue;
        }
        uint32_t cycle = cycleRaw - cycleSub;
        if (cycle > (120u - (2u + filtScl) / divider)) {
            divider *= 2u;
            continue;
        }
        uint32_t rate = (pclkHz / divider) /
                        (cycle + 2u + (2u + filtScl) / divider);
        uint32_t err = (baud > rate) ? (baud - rate) : (rate - baud);
        if (err < bestError) {
            bestError = err;
            bestPre = prescale;
            bestDivider = divider;
            bestCycle = cycle;
            if (err == 0u) {
                break;
            }
        }
        divider *= 2u;
    }

    uint32_t high = (bestCycle - (2u + filtScl) / bestDivider) / 2u;
    uint32_t highLimit = bestCycle - 52u * pclkHz / baud / bestDivider / 100u + 1u;
    while (high > highLimit && high > 0u) {
        high--;
    }
    uint32_t h = pclkHz / baud / bestDivider / 2u;
    if (h > 0u) {
        h--;
    }
    uint32_t v = pclkHz / baud / bestDivider / 4u;
    if (v > 0u) {
        v--;
    }

    *pre     = bestPre;
    *hi      = high;
    *lo      = bestCycle - high;
    *hold    = h;
    *dataVd  = v;
}

void lpi2cMasterInit(I2C_TypeDef *r, uint32_t pclkHz, uint32_t baud)
{
    uint32_t pre, hi, lo, hold, vd;

    if (baud < 10000u) {
        baud = 10000u;
    }

    lpi2cSoftReset(r);

    r->MCR0_f.CLKSRC  = 0u;          /* functional clock = PCLK   */
    r->MCR0_f.SLEEPEN = 1u;
    r->MCR2_f.PINCFG  = 0u;          /* open-drain pads           */
    r->MCR2_f.IGNACK  = 0u;
    r->MCR1           = 0u;
    r->MCR3           = 0u;          /* no glitch filters         */

    i2cTimingFields(pclkHz, baud, &pre, &hi, &lo, &hold, &vd);

    r->MCCR = (((hi   & 0x3Fu) << I2C_MCCR_CLKHI_Pos)  |
               ((lo   & 0x3Fu) << I2C_MCCR_CLKLO_Pos)  |
               ((hold & 0x3Fu) << I2C_MCCR_SETHOLD_Pos)|
               ((vd   & 0x3Fu) << I2C_MCCR_DATAVD_Pos));
    r->MCR2_f.PRESCALE = pre & 0x7u;

    r->MCR0_f.MEN = 1u;
}

uint8_t lpi2cWrite(I2C_TypeDef *r, uint8_t addr,
                   const uint8_t *data, size_t len, bool stop)
{
    uint8_t st = startAddr(r, addr, 0u);
    if (st != kI2cOk) {
        return st;
    }
    for (size_t i = 0; i < len; i++) {
        st = waitTxReady(r);
        if (st != kI2cOk) {
            return st;
        }
        r->MTDR = (uint32_t)data[i];
    }
    return stop ? sendStop(r) : kI2cOk;
}

uint8_t lpi2cRead(I2C_TypeDef *r, uint8_t addr,
                  uint8_t *buf, size_t len, bool stop)
{
    uint8_t st = startAddr(r, addr, 1u);
    if (st != kI2cOk) {
        return st;
    }
    st = readBytes(r, buf, len);
    if (st != kI2cOk) {
        return st;
    }
    return stop ? sendStop(r) : kI2cOk;
}

uint8_t lpi2cWriteRead(I2C_TypeDef *r, uint8_t addr,
                       const uint8_t *w, size_t wn,
                       uint8_t *buf, size_t rn, bool stop)
{
    uint8_t st = startAddr(r, addr, 0u);
    if (st != kI2cOk) {
        return st;
    }
    for (size_t i = 0; i < wn; i++) {
        st = waitTxReady(r);
        if (st != kI2cOk) {
            return st;
        }
        r->MTDR = (uint32_t)w[i];
    }
    /* repeated START + read address */
    st = startAddr(r, addr, 1u);
    if (st != kI2cOk) {
        return st;
    }
    st = readBytes(r, buf, rn);
    if (st != kI2cOk) {
        return st;
    }
    return stop ? sendStop(r) : kI2cOk;
}

/* ------------------------------------------------------------------ */
/* slave                                                               */
/* ------------------------------------------------------------------ */
void lpi2cSlaveInit(I2C_TypeDef *r, uint8_t addr)
{
    /* reset the slave logic, but keep SCR0 itself (RESET is self clearing) */
    r->SCR0 = I2C_SCR0_RESET_Msk;
    r->SCR0 = 0u;

    /* SAMR.ADDR0 is a 10-bit field that starts at bit 1: the register holds
       the address byte (addr << 1), measured against the SPL build (its
       SAMR read back 0xA0 for a slave at 0x50; writing 0x50 there = address
       0x28 and the slave never acknowledges).                            */
    r->SAMR = ((uint32_t)addr & 0x7Fu) << I2C_SAMR_ADDR0_Pos;

    /* stall SCL while the CPU has not serviced TXE/RXNE yet — this is what
       lets a 96 MHz core keep up with a 400 kHz bus                   */
    r->SCR1 = I2C_SCR1_TXSTALL_Msk | I2C_SCR1_RXSTALL_Msk;

    /* same filter/timing words the SPL derived for PCLK at 96 MHz:
       FILTSDA = 1, FILTSCL = 1 (4-cycle input filter, ≈ 42 ns),
       DATAVD = 0, CLKHOLD = 7 (≈ 100 ns hold)                        */
    r->SCR3 = (1u << I2C_SCR3_FLTSDA_Pos) | (1u << I2C_SCR3_FLTSCL_Pos) |
              (7u << I2C_SCR3_CLKHOLD_Pos);

    r->SICR = 0u;          /* write-0-to-clear: drop every flag */

    r->SIER = I2C_SISR_TXE_Msk | I2C_SISR_RXNE_Msk | I2C_SISR_ADDR_Msk |
              I2C_SISR_RESTART_Msk | I2C_SISR_STOP_Msk |
              I2C_SISR_BIT_Msk | I2C_SISR_FIFO_Msk;

    r->SCR0_f.FLTEN = 1u;  /* the SPL enabled the digital filter */
    r->SCR0_f.SEN   = 1u;
}

void lpi2cDeinit(I2C_TypeDef *r)
{
    r->MIER = 0u;
    r->SIER = 0u;
    r->MCR0_f.MEN = 0u;
    r->SCR0_f.SEN = 0u;
}
