#include "OPA.h"

OPAClass OPA;

OPA_TypeDef *OPAClass::reg(Index which) {
    return (which == OPA2) ? CW_OPA2 : CW_OPA1;
}

void OPAClass::begin(Index which, Mode mode, Gain gain, uint8_t bias) {
    CW_SYSCTRL->APBEN2 |= (SYSCTRL_KEY | SYSCTRL_APB2_PERIPH_OPA);
    OPA_TypeDef *o = reg(which);

    o->CR_f.EN  = 0u;                         /* program while off */
    o->CR_f.MODE = (uint32_t)mode;
    o->CR_f.AMP  = (uint32_t)gain;
    o->CR_f.BIAS = (uint32_t)(bias & 0x7u);
    o->CR_f.EN   = 1u;
}

void OPAClass::end(Index which) {
    reg(which)->CR_f.EN = 0u;
}

void OPAClass::enableInputP(Index which, uint8_t ch) {
    OPA_TypeDef *o = reg(which);
    if (ch >= 1u && ch <= 4u) o->CR |= (1u << (3u + ch));   /* INP1EN = bit 4 */
}

void OPAClass::enableInputN(Index which, uint8_t ch) {
    OPA_TypeDef *o = reg(which);
    if (ch >= 1u && ch <= 2u) o->CR |= (1u << (7u + ch));   /* INN1EN = bit 8 */
}

void OPAClass::clearInputs(Index which) {
    OPA_TypeDef *o = reg(which);
    o->CR &= ~((0xFu << 4) | (0x3u << 8));
}

bool OPAClass::enabled(Index which) {
    return (reg(which)->CR & 0x1u) != 0u;
}

uint32_t OPAClass::raw(Index which) {
    return reg(which)->CR;
}
