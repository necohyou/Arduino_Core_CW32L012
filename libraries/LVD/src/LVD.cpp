#include "LVD.h"
#include "cw32l012_lvd.h"

LVDClass LVD;

/* the library owns the vector so sketches only register a callback */
extern "C" void LVD_IRQHandler(void) {
    bool hit = (CW_LVD->SR & LVD_SR_INTF_Msk) != 0u;
    CW_LVD->SR = 0u;                       /* clear INTF (FLTV is read-only) */
    if (hit && LVD._cb) LVD._cb();
}

bool LVDClass::begin(float thresholdV, bool resetOnTrip) {
    /* snap to the nearest of the eight steps */
    int idx = (int)((thresholdV - 1.8f) / 0.4f + 0.5f);
    if (idx < 0) idx = 0;
    if (idx > 7) idx = 7;
    _vth = 1.8f + 0.4f * (float)idx;

    CW_LVD->CR0 = 0u;                      /* off while we program it,
                                              CR1 (IE / edge bits) is left
                                              alone so re-arming keeps the
                                              interrupt configuration */
    CW_LVD->CR0_f.VTH    = (uint32_t)idx;  /* VTH field is bits [6:4] */
    CW_LVD->CR0_f.ACTION = resetOnTrip ? 1u : 0u;
    CW_LVD->CR0_f.SOURCE = 0u;             /* VDDA by default */
    CW_LVD->CR0_f.EN     = 1u;
    return true;
}

void LVDClass::end() {
    CW_LVD->CR0_f.EN = 0u;
    enableInterrupt(false);
}

bool LVDClass::isEnabled() const {
    return (CW_LVD->CR0 & LVD_CR0_EN_Msk) != 0u;
}

void LVDClass::setFilter(uint8_t timeCode, bool sysclk) {
    CW_LVD->CR1_f.FLTTIME = (uint32_t)(timeCode & 0x7u);
    CW_LVD->CR0_f.FLTCLK  = sysclk ? 1u : 0u;
}

bool LVDClass::below() {
    return (CW_LVD->SR & LVD_SR_FLTV_Msk) != 0u;
}

bool LVDClass::filtered() {
    return (CW_LVD->SR & LVD_SR_FLTV_Msk) != 0u;
}

bool LVDClass::tripped() {
    bool hit = (CW_LVD->SR & LVD_SR_INTF_Msk) != 0u;
    if (hit) CW_LVD->SR = 0u;
    return hit;
}

void LVDClass::enableInterrupt(bool on) {
    if (on) {
        CW_LVD->CR1_f.LEVEL = 0u;          /* edge mode: FALL only */
        CW_LVD->CR1_f.FALL  = 1u;
        CW_LVD->CR1_f.IE    = 1u;
        NVIC_ClearPendingIRQ(LVD_IRQn);
        NVIC_EnableIRQ(LVD_IRQn);
    } else {
        CW_LVD->CR1_f.IE = 0u;
        CW_LVD->CR1_f.FALL = 0u;
        NVIC_DisableIRQ(LVD_IRQn);
    }
}

