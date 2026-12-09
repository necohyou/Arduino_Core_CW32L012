#include "VC.h"

VCClass VC;

VC_TypeDef *VCClass::reg(Index which) {
    switch (which) {
        case VC1: return CW_VC1;
        case VC2: return CW_VC2;
        case VC3: return CW_VC3;
        default:  return CW_VC4;
    }
}

void VCClass::begin(Index which, uint8_t inP, uint8_t inN, bool hysteresis) {
    CW_SYSCTRL->APBEN1 |= (SYSCTRL_KEY | SYSCTRL_APB1_PERIPH_VC);
    VC_TypeDef *c = reg(which);

    c->CR0 = 0u;
    c->CR0_f.HYS   = hysteresis ? 1u : 0u;
    c->CR0_f.INP   = (uint32_t)(inP & 0x3u);
    c->CR0_f.INN   = (uint32_t)(inN & 0x3u);
    c->CR0_f.POL   = 0u;
    c->CR0_f.WINDOW = 0u;
    c->CR0_f.EN    = 1u;
    c->CR1 = 0u;                       /* no blanking / edge ints yet */
}

void VCClass::end(Index which) {
    reg(which)->CR0_f.EN = 0u;
}

bool VCClass::output(Index which) {
    return (reg(which)->SR & VC_SR_FLTV_Msk) != 0u;
}

bool VCClass::tripped(Index which) {
    bool hit = (reg(which)->SR & VC_SR_INTF_Msk) != 0u;
    if (hit) reg(which)->SR = 0u;
    return hit;
}

void VCClass::enableInterrupt(Index which, bool on) {
    VC_TypeDef *c = reg(which);
    if (on) {
        c->CR1_f.RISEIE = 1u;
        c->CR1_f.FALLIE = 1u;
        c->CR0_f.IE = 1u;
        int irq = (which == VC1 || which == VC3) ? (int)VC13_IRQn : (int)VC24_IRQn;
        NVIC_ClearPendingIRQ((IRQn_Type)irq);
        NVIC_EnableIRQ((IRQn_Type)irq);
    } else {
        c->CR0_f.IE = 0u;
        c->CR1_f.RISEIE = 0u;
        c->CR1_f.FALLIE = 0u;
    }
}

void VCClass::refEnable(uint8_t div, bool fromVin) {
    CW_SYSCTRL->APBEN1 |= (SYSCTRL_KEY | SYSCTRL_APB1_PERIPH_VC);
    CW_VC12REF->REF_f.DIV = (uint32_t)(div & 0x7u);
    CW_VC12REF->REF_f.VIN = fromVin ? 1u : 0u;
    CW_VC12REF->REF_f.EN  = 1u;
}

extern "C" void VC13_IRQHandler(void) {
    if ((CW_VC1->SR & VC_SR_INTF_Msk) != 0u) { CW_VC1->SR = 0u; if (VC._cb[VCClass::VC1]) VC._cb[VCClass::VC1](); }
    if ((CW_VC3->SR & VC_SR_INTF_Msk) != 0u) { CW_VC3->SR = 0u; if (VC._cb[VCClass::VC3]) VC._cb[VCClass::VC3](); }
}

extern "C" void VC24_IRQHandler(void) {
    if ((CW_VC2->SR & VC_SR_INTF_Msk) != 0u) { CW_VC2->SR = 0u; if (VC._cb[VCClass::VC2]) VC._cb[VCClass::VC2](); }
    if ((CW_VC4->SR & VC_SR_INTF_Msk) != 0u) { CW_VC4->SR = 0u; if (VC._cb[VCClass::VC4]) VC._cb[VCClass::VC4](); }
}

