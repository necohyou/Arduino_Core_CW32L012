#include "DMA.h"

DMAClass DMA;

static DMACHANNEL_TypeDef *chan(uint8_t n) {
    switch (n) {
        case 0:  return CW_DMACHANNEL1;
        case 1:  return CW_DMACHANNEL2;
        case 2:  return CW_DMACHANNEL3;
        default: return CW_DMACHANNEL4;
    }
}

void DMAClass::begin() {
    CW_SYSCTRL->AHBEN |= (SYSCTRL_KEY | SYSCTRL_AHB_PERIPH_DMA);
}

bool DMAClass::start(uint8_t channel, const void *src, void *dst, uint32_t count,
                     uint8_t size, bool srcInc, bool dstInc, int8_t hardsrc) {
    if (count == 0 || count > 0xFFFFu) return false;
    begin();

    DMACHANNEL_TypeDef *c = chan(channel);
    c->CSR = 0u;

    uint8_t sz;
    switch (size) {
        case 1:  sz = 0; break;
        case 2:  sz = 1; break;
        case 4:  sz = 2; break;
        default: return false;
    }

    c->SRCADDR = (uint32_t)src;
    c->DSTADDR = (uint32_t)dst;

    bool hw = (hardsrc >= 0);
    /*
      Only block mode (TRANS=1) with REPEAT=1 actually moves data on this
      silicon, even for a pure memory-to-memory run driven by SOFTSRC; the
      bulk mode leaves the channel idle with CCNT untouched (measured).
    */
    c->CNT = count | (1u << 16);

    c->TRIG = 0u;
    if (hw) {
        c->TRIG_f.TYPE    = 1u;                 /* hardware request */
        c->TRIG_f.HARDSRC = (uint32_t)hardsrc;
    }

    c->CSR_f.SIZE    = sz;
    c->CSR_f.SRCINC  = srcInc ? 1u : 0u;
    c->CSR_f.DSTINC  = dstInc ? 1u : 0u;
    c->CSR_f.TRANS   = 1u;                      /* block mode for everything */
    c->CSR_f.EN      = 1u;

    if (!hw) c->TRIG_f.SOFTSRC = 1u;            /* kick the transfer */
    return true;
}

bool DMAClass::copy(uint8_t channel, const void *src, void *dst, uint32_t count,
                    uint8_t size, uint32_t timeoutUs) {
    CW_DMA->ICR = (1u << (4u * channel));       /* drop a stale TC */
    if (!start(channel, src, dst, count, size, true, true, -1)) return false;
    DMACHANNEL_TypeDef *c = chan(channel);
    uint32_t t0 = micros();
    while (!c->CSR_f.TC) {
        if (c->CSR_f.TE) return false;
        if (micros() - t0 > timeoutUs) return false;
    }
    CW_DMA->ICR = (1u << (4u * channel));
    return true;
}

bool DMAClass::busy(uint8_t channel) {
    DMACHANNEL_TypeDef *c = chan(channel);
    return c->CSR_f.EN && !c->CSR_f.TC;
}

bool DMAClass::done(uint8_t channel) {
    DMACHANNEL_TypeDef *c = chan(channel);
    if (!c->CSR_f.TC) return false;
    CW_DMA->ICR = (1u << (4u * channel));       /* drop the TC flag */
    return true;
}

void DMAClass::stop(uint8_t channel) {
    DMACHANNEL_TypeDef *c = chan(channel);
    c->CSR_f.EN = 0u;
    CW_DMA->ICR = (1u << (4u * channel));
}

uint32_t DMAClass::remaining(uint8_t channel) {
    return chan(channel)->CCNT_f.CCNT;
}
