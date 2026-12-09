#include "IRMOD.h"

IRMODClass IRMOD;

void IRMODClass::begin(uint8_t mode, bool invert) {
    CW_IRMOD->CR = 0u;                  /* carrier off while programming */
    CW_IRMOD->CR_f.MOD  = (uint32_t)(mode & 0xFu);
    CW_IRMOD->CR_f.INV  = invert ? 1u : 0u;
    CW_IRMOD->CR_f.IRSW = 0u;
}

void IRMODClass::end() {
    CW_IRMOD->CR = 0u;
}

void IRMODClass::data(bool level) {
    CW_IRMOD->CR_f.IRSW = level ? 1u : 0u;
}

void IRMODClass::setMode(uint8_t mode) {
    CW_IRMOD->CR_f.MOD = (uint32_t)(mode & 0xFu);
}

void IRMODClass::setInvert(bool invert) {
    CW_IRMOD->CR_f.INV = invert ? 1u : 0u;
}

void IRMODClass::uart3Carrier(uint8_t timer, bool orMode) {
    /* UART3_TXD modes live at 0x0C .. 0x0F, AND variants 0x0C 0x0E */
    uint8_t mode;
    switch (timer) {
        case 1:  mode = 0x0C; break;
        case 2:  mode = 0x0D; break;
        case 3:  mode = 0x0E; break;
        default: mode = 0x0F; break;
    }
    if (orMode && (mode == 0x0C || mode == 0x0E)) mode += 1;   /* OR variant */
    begin(mode);
}
