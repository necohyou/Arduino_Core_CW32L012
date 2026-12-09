/*
  EEPROM.h - flash-backed EEPROM emulation for CW32L012x8.

  One 512-byte flash page (the last page, 0xFE00..0xFFFF) is used as the
  EEPROM.  The linker script stops the sketch at 0xFE00, so code and data
  can never collide with it.

  Semantics follow the AVR EEPROM library: write() only touches the RAM
  buffer, commit() erases the page and writes the whole buffer back.
  A commit costs one page erase (~10 ms), so do not call it in a tight loop.
*/
#pragma once

#include <Arduino.h>

#define EEPROM_SIZE 512

class EEPROMClass {
public:
    /* pull the page into RAM.  Called automatically by the first access. */
    bool begin();
    void end();

    uint8_t read(int idx);
    void    write(int idx, uint8_t val);
    bool    update(int idx, uint8_t val);   /* write only if the value differs */
    bool    commit();                       /* erase page + write buffer back  */
    bool    erase();                        /* clear buffer, then commit       */

    void clear();                           /* buffer = 0xFF (no flash write)  */
    uint16_t length() const { return EEPROM_SIZE; }

private:
    void load();
    uint8_t _buf[EEPROM_SIZE];
    bool _loaded;
};

extern EEPROMClass EEPROM;
