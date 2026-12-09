/*
  SD.h — SD card + FAT16 read support for the CW32L012x8 Arduino core.

  Two layers in one small library:

    * block layer  — SPI-mode SD initialisation (CMD0 / CMD8 / ACMD41 / CMD58 /
      CMD16) plus readBlock() / writeBlock() with CMD17 / CMD24.  CS is a plain
      GPIO the sketch chooses (default PA04, the pad the bench rig wires to GP4).
    * file layer   — mounts the FAT16 super-floppy volume on the card (no MBR
      partition table) and reads files by their 8.3 name: open / read / seek /
      available.  Long file names are not used.

  The SPI side is SPI1 pinmuxed through the core table:

      CS = PA04 (any GPIO), SCK = PA05, MISO = PA06, MOSI = PA07

  and can be moved with begin(cs, sck, mosi, miso).  The bus runs at 2 MHz for
  data transfers, which is what the standard Arduino SD library uses after
  initialisation.
*/

#ifndef SD_H
#define SD_H

#include <stdint.h>
#include <stddef.h>
#include "Arduino.h"
#include "cw32l012_spi.h"
#include "PinMux.h"

class SdFile {
public:
    SdFile();

    bool     open(const char *path);       /* "README.TXT" or "/README.TXT" */
    void     close();
    bool     isOpen() const { return _open; }
    uint32_t size() const { return _size; }
    uint32_t position() const { return _pos; }
    const char *name() const { return _name; }

    int      read();                       /* -1 at end of file */
    size_t   read(void *buf, size_t len);
    int      available() const { return (int)(_size - _pos); }
    bool     seek(uint32_t pos);

private:
    friend class SDClass;

    uint32_t _first;                       /* first cluster */
    uint32_t _pos;
    uint32_t _size;
    uint32_t _bufSec;                      /* file sector the buffer holds */
    bool     _open;
    bool     _bufValid;
    uint8_t  _buf[512];
    char     _name[13];

    bool     loadSector(uint32_t fileSec);
};

class SDClass {
public:
    SDClass();

    bool begin(uint8_t csPin = PA04);
    bool begin(uint8_t csPin, uint8_t sck, uint8_t mosi, uint8_t miso);
    void end();

    bool     mounted() const { return _mounted; }
    uint32_t sectorCount() const { return _blocks; }
    uint16_t sectorSize() const { return _sectorSize; }
    uint32_t clusterCount() const { return _clusters; }
    uint32_t rootLba() const { return _rootLba; }
    uint16_t rootEntries() const { return _rootEntries; }

    /* diagnostic: issue CMD17 and return the first n raw bytes of the
       response stream (holds CS low for the whole dump) */
    bool rawCmd17(uint32_t lba, uint8_t *out, uint16_t n);

    /* SCK = PCLK / (2*(n+1)); the default is a conservative 125 kHz that
       works on long jumper wires and slow cards.  Raise it (4-20 MHz) once
       the wiring is clean. */
    void setClockHz(uint32_t hz);

    bool readBlock(uint32_t lba, uint8_t *buf);
    bool writeBlock(uint32_t lba, const uint8_t *buf);

    /* file layer (FAT16 super-floppy, 8.3 names) */
    SdFile open(const char *path);
    bool   exists(const char *path);
    /* fills up to max names with 12 characters + NUL, returns the count */
    int    listRoot(char (*names)[13], int max);

    /* diagnostics */
    uint8_t  lastError() const { return _err; }
    uint32_t lastResponse() const { return _lastR1; }

    /* internal, used by SdFile */
    bool readClusterSector(uint32_t cluster, uint16_t index, uint8_t *buf);

private:
    bool    spiInit(uint8_t sck, uint8_t mosi, uint8_t miso);
    uint8_t xfer(uint8_t v);
    uint8_t cmd(uint8_t c, uint32_t arg, uint8_t crc);
    bool    waitReady(uint32_t ms);
    bool    acmd(uint8_t c, uint32_t arg, uint8_t crc);
    bool    mountFat();

    uint8_t  _cs;
    uint8_t  _sck, _mosi, _miso;
    uint8_t  _sckOn, _mosiOn, _misoOn, _csOn;
    bool     _begun;
    bool     _mounted;
    bool     _highCapacity;
    uint8_t  _err;
    uint32_t _lastR1;

    uint32_t _blocks;         /* total sectors from the BPB */
    uint16_t _sectorSize;
    uint8_t  _secPerClus;
    uint32_t _fatLba;
    uint32_t _rootLba;
    uint16_t _rootEntries;
    uint32_t _dataLba;
    uint32_t _clusters;

    /* one FAT sector cache */
    uint32_t _fatCacheLba;
    uint8_t  _fatCache[512];
    bool     _fatCacheValid;

    friend class SdFile;
    friend bool sd_walk(SDClass &, uint32_t, uint32_t, uint32_t &, uint16_t &);
};

extern SDClass SD;

#endif /* SD_H */
