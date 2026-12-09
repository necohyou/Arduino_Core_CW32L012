#include "EEPROM.h"

/* last page of the 64 KB flash: page 127, 0xFE00..0xFFFF */
static const uint32_t kEeBase  = 0x0000FE00u;
static const uint16_t kEePage  = 127u;
static const uint32_t kFlashKey = 0x5A5A0000u;
static const uint32_t kModeWrite = 0x01u;
static const uint32_t kModeErase = 0x02u;

EEPROMClass EEPROM;

static inline void eeWaitIdle() { while (CW_FLASH->ISR_f.BUSY) { } }

static void eePageUnlock() {
    CW_FLASH->PAGELOCK = kFlashKey | (CW_FLASH->PAGELOCK | (1u << (kEePage / 8u)));
}
static void eePageLock() {
    CW_FLASH->PAGELOCK = kFlashKey | (CW_FLASH->PAGELOCK & ~(1u << (kEePage / 8u)));
}

void EEPROMClass::load() {
    if (_loaded) return;
    memcpy(_buf, (const void *)kEeBase, EEPROM_SIZE);
    _loaded = true;
}

bool EEPROMClass::begin() {
    load();
    return true;
}

void EEPROMClass::end() {
    _loaded = false;          /* next access re-reads the flash */
}

void EEPROMClass::clear() {
    load();
    memset(_buf, 0xFF, EEPROM_SIZE);
}

uint8_t EEPROMClass::read(int idx) {
    if (idx < 0 || idx >= EEPROM_SIZE) return 0xFF;
    load();
    return _buf[idx];
}

void EEPROMClass::write(int idx, uint8_t val) {
    if (idx < 0 || idx >= EEPROM_SIZE) return;
    load();
    _buf[idx] = val;
}

bool EEPROMClass::update(int idx, uint8_t val) {
    if (idx < 0 || idx >= EEPROM_SIZE) return false;
    load();
    if (_buf[idx] == val) return false;
    _buf[idx] = val;
    return true;
}

bool EEPROMClass::commit() {
    load();

    /* the flash controller clock is gated at reset: without it erase and
       program are silently dropped (reads still work, which is why this
       only shows up as a failed commit) */
    CW_SYSCTRL->AHBEN |= (SYSCTRL_KEY | SYSCTRL_AHB_PERIPH_FLASH);

    __disable_irq();              /* a flash write must not be interrupted */
    eeWaitIdle();
    CW_FLASH->ICR = 0x00;
    uint32_t cr1bak = CW_FLASH->CR1;
    uint32_t cr2bak = CW_FLASH->CR2;
    eePageUnlock();

    /* page erase */
    CW_FLASH->CR1 = kFlashKey | (cr1bak | kModeErase);
    *(volatile uint8_t *)kEeBase = 0x00;
    eeWaitIdle();
    CW_FLASH->CR1 = kFlashKey | cr1bak;
    CW_FLASH->CR2 = kFlashKey | cr2bak;

    /* half-word program: 256 writes, one BUSY wait each */
    CW_FLASH->CR1 = kFlashKey | (cr1bak | kModeWrite);
    for (uint16_t i = 0; i < EEPROM_SIZE / 2; i++) {
        ((volatile uint16_t *)kEeBase)[i] = ((const uint16_t *)_buf)[i];
        eeWaitIdle();
    }
    CW_FLASH->CR1 = kFlashKey | cr1bak;
    CW_FLASH->CR2 = kFlashKey | cr2bak;
    eePageLock();

    uint32_t status = CW_FLASH->ISR;
    CW_FLASH->ICR = 0x00;
    __enable_irq();

    bool ok = (memcmp(_buf, (const void *)kEeBase, EEPROM_SIZE) == 0);
    (void)status;
    return ok;
}

bool EEPROMClass::erase() {
    clear();
    return commit();
}
