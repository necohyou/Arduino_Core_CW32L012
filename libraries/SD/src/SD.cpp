/*
  SD.cpp — SD card block layer + FAT16 read layer, pure register SPI.
*/

#include "SD.h"

SDClass SD;

SDClass::SDClass()
    :
      _cs((uint8_t)PA04), _sck((uint8_t)PA05), _mosi((uint8_t)PA07), _miso((uint8_t)PA06),
      _sckOn(0xFFu), _mosiOn(0xFFu), _misoOn(0xFFu), _csOn(0xFFu),
      _begun(false), _mounted(false), _highCapacity(false), _err(0), _lastR1(0),
      _blocks(0), _sectorSize(512), _secPerClus(1), _fatLba(0), _rootLba(0),
      _rootEntries(0), _dataLba(0), _clusters(0),
      _fatCacheLba(0), _fatCacheValid(false)
{
}

/* ------------------------------------------------------------------ */
/* SPI plumbing                                                        */
/* ------------------------------------------------------------------ */
void SDClass::setClockHz(uint32_t hz)
{
    if (hz < 20000u) hz = 20000u;
    uint32_t pclk = Clock.pclkHz();
    uint8_t n = 0x7Fu;
    for (uint8_t k = 0; k < 0x7Fu; k++) {          /* smallest n that fits */
        if (pclk / (2u * (uint32_t)(k + 1u)) <= hz) { n = k; break; }
    }
    SPI_TypeDef *r = CW_SPI1;
    r->CR2_f.EN = 0u;
    r->CR1 = (r->CR1 & ~SPI_CR1_BR_Msk) | ((uint32_t)n << SPI_CR1_BR_Pos);
    r->CR2_f.EN = 1u;
}

uint8_t SDClass::xfer(uint8_t v)
{
    SPI_TypeDef *r = CW_SPI1;
    while ((r->ISR & SPI_ISR_TXE_Msk) == 0u) {
    }
    r->DR = (uint32_t)v;
    while ((r->ISR & SPI_ISR_RXNE_Msk) == 0u) {
    }
    return (uint8_t)r->DR;
}

bool SDClass::spiInit(uint8_t sck, uint8_t mosi, uint8_t miso)
{
    if (!cw::canRoute(sck, cw::PinFunction::SPI1_SCK) ||
        !cw::canRoute(mosi, cw::PinFunction::SPI1_MOSI) ||
        !cw::canRoute(miso, cw::PinFunction::SPI1_MISO) ||
        cw::pinOwnedByOscillator(sck) || cw::pinOwnedByOscillator(mosi) ||
        cw::pinOwnedByOscillator(miso)) {
        return false;
    }

    Clock.enable(CW_PERIPH_GPIOA);
    Clock.enable(CW_PERIPH_GPIOB);
    Clock.enable(CW_PERIPH_GPIOC);
    Clock.enable(CW_PERIPH_GPIOF);
    Clock.enable(CW_PERIPH_SPI1);

    cw::attachPinTracked(_sckOn,  sck,  cw::PinFunction::SPI1_SCK,  GPIO_MODE_OUTPUT_PP);
    cw::attachPinTracked(_mosiOn, mosi, cw::PinFunction::SPI1_MOSI, GPIO_MODE_OUTPUT_PP);
    cw::attachPinTracked(_misoOn, miso, cw::PinFunction::SPI1_MISO, GPIO_MODE_INPUT_PULLUP);

    SPI_TypeDef *r = CW_SPI1;
    r->CR2_f.EN = 0u;
    r->CR1 = SPI_CR1_MSTR_Msk | SPI_CR1_SSM_Msk | (7u << SPI_CR1_WIDTH_Pos) |
             (0x5Fu << SPI_CR1_BR_Pos);    /* PCLK/192 -> 125 kHz */
    r->SSI = 1u;                           /* software NSS: master, NSS high */
    r->CR1 |= SPI_CR1_SMP_Msk;             /* sample late in the bit: the level
                                              shifter on the rig needs the extra
                                              hold time, otherwise MISO lags one
                                              byte behind */
    r->CR2_f.EN = 1u;
    return true;
}

bool SDClass::begin(uint8_t csPin)
{
    return begin(csPin, PA05, PA07, PA06);
}

bool SDClass::begin(uint8_t csPin, uint8_t sck, uint8_t mosi, uint8_t miso)
{
    _cs = csPin;
    _begun = false;
    _mounted = false;
    _fatCacheValid = false;
    _err = 0;

    if (!spiInit(sck, mosi, miso)) {
        _err = 1;                          /* pin cannot carry SPI1 */
        return false;
    }

    pinMode(_cs, OUTPUT);
    digitalWrite(_cs, HIGH);

    /* 80 clocks with CS high puts every card into SPI mode */
    for (uint8_t i = 0; i < 10; i++) {
        xfer(0xFF);
    }

    /* CMD0: go idle */
    digitalWrite(_cs, LOW);
    xfer(0xFF);
    xfer(0x40); xfer(0); xfer(0); xfer(0); xfer(0); xfer(0x95);
    uint8_t r1 = 0xFF;
    for (uint8_t i = 0; i < 8 && (r1 & 0x80u); i++) {
        r1 = xfer(0xFF);
    }
    xfer(0xFF);
    digitalWrite(_cs, HIGH);
    xfer(0xFF);
    _lastR1 = r1;
    if (r1 != 0x01) {
        _err = 2;                          /* card did not enter SPI mode */
        return false;
    }

    /* CMD8: interface condition, 2.7-3.6 V, check pattern 0x1AA */
    digitalWrite(_cs, LOW);
    xfer(0xFF);
    xfer(0x48); xfer(0); xfer(0); xfer(0x01); xfer(0xAA); xfer(0x87);
    r1 = 0xFF;
    for (uint8_t i = 0; i < 8 && (r1 & 0x80u); i++) {
        r1 = xfer(0xFF);
    }
    uint32_t echo = 0;
    if (r1 == 0x01) {
        for (uint8_t i = 0; i < 4; i++) {
            echo = (echo << 8) | xfer(0xFF);
        }
    }
    xfer(0xFF);
    digitalWrite(_cs, HIGH);
    xfer(0xFF);

    /* ACMD41 until the card leaves idle (HCS set: SDHC/SDXC may answer) */
    uint32_t t0 = millis();
    do {
        if (cmd(55, 0, 0xFF) > 0x01u) break;
        r1 = cmd(41, 0x40000000u, 0xFF);
    } while (r1 != 0x00 && (millis() - t0) < 1000u);
    if (r1 != 0x00) {
        _err = 3;                          /* ACMD41 timeout */
        return false;
    }

    /* CMD58: OCR, keep the CCS bit to know the address mode */
    digitalWrite(_cs, LOW);
    xfer(0xFF);
    xfer(0x7A); xfer(0); xfer(0); xfer(0); xfer(0); xfer(0xFF);
    r1 = 0xFF;
    for (uint8_t i = 0; i < 8 && (r1 & 0x80u); i++) {
        r1 = xfer(0xFF);
    }
    uint32_t ocr = 0;
    if (r1 == 0x00) {
        for (uint8_t i = 0; i < 4; i++) {
            ocr = (ocr << 8) | xfer(0xFF);
        }
    }
    xfer(0xFF);
    digitalWrite(_cs, HIGH);
    xfer(0xFF);
    _lastR1 = r1;
    if (r1 != 0x00) {
        _err = 4;
        return false;
    }
    _highCapacity = ((ocr & 0x40000000u) != 0u);

    /* block length: SD cards default to 512 bytes; CMD16 is optional and
       some small cards answer it with an error, so it is not sent. */


    _begun = true;
    if (!mountFat()) {
        return false;
    }
    return true;
}

void SDClass::end()
{
    CW_SPI1->CR2_f.EN = 0u;
    cw::detachPinTracked(_sckOn,  cw::PinFunction::SPI1_SCK);
    cw::detachPinTracked(_mosiOn, cw::PinFunction::SPI1_MOSI);
    cw::detachPinTracked(_misoOn, cw::PinFunction::SPI1_MISO);
    _begun = false;
    _mounted = false;
}

uint8_t SDClass::cmd(uint8_t c, uint32_t arg, uint8_t crc)
{
    digitalWrite(_cs, LOW);
    delayMicroseconds(10);                  /* let the card see CS fall before
                                               the first clock edge */
    xfer(0xFF);
    xfer((uint8_t)(0x40u | c));
    xfer((uint8_t)(arg >> 24));
    xfer((uint8_t)(arg >> 16));
    xfer((uint8_t)(arg >> 8));
    xfer((uint8_t)arg);
    xfer(crc);

    uint8_t r1 = 0xFF;
    for (uint8_t i = 0; i < 8 && (r1 & 0x80u); i++) {
        r1 = xfer(0xFF);
    }
    _lastR1 = r1;
    return r1;
}

bool SDClass::acmd(uint8_t c, uint32_t arg, uint8_t crc)
{
    if (cmd(55, 0, 0xFF) > 0x01u) {
        digitalWrite(_cs, HIGH); xfer(0xFF);
        return false;
    }
    uint8_t r1 = cmd(c, arg, crc);
    digitalWrite(_cs, HIGH); xfer(0xFF);
    return r1 == 0x00;
}

bool SDClass::rawCmd17(uint32_t lba, uint8_t *out, uint16_t n)
{
    if (!_begun) return false;
    uint32_t arg = _highCapacity ? lba : (lba << 9);
    if (cmd(17, arg, 0xFF) != 0x00) {
        digitalWrite(_cs, HIGH); xfer(0xFF);
        return false;
    }
    for (uint16_t i = 0; i < n; i++) {
        out[i] = xfer(0xFF);
    }
    digitalWrite(_cs, HIGH); xfer(0xFF);
    return true;
}

bool SDClass::readBlock(uint32_t lba, uint8_t *buf)
{
    if (!_begun) return false;

    uint32_t arg = _highCapacity ? lba : (lba << 9);

    /* A card that was left mid-stream (a previous read abandoned after the
       token, a bus glitch) answers the next CMD17 with 0xFF forever.  A
       deselect gap plus 16 clocks puts both sides back on a byte boundary,
       so retry a couple of times before giving up. */
    for (uint8_t attempt = 0; attempt < 3; attempt++) {
        digitalWrite(_cs, HIGH);
        delayMicroseconds(10);
        xfer(0xFF); xfer(0xFF);             /* 16 clocks with CS high */
        delayMicroseconds(10);

        if (cmd(17, arg, 0xFF) != 0x00) {
            digitalWrite(_cs, HIGH); xfer(0xFF);
            _err = 6;
            continue;
        }
        uint32_t guard = 0;
        uint8_t token = 0xFF;
        while (token == 0xFF && guard++ < 20000u) {
            token = xfer(0xFF);
        }
        if (token != 0xFE) {
            digitalWrite(_cs, HIGH); xfer(0xFF);
            _err = 7;
            continue;
        }
        for (uint16_t i = 0; i < 512; i++) {
            buf[i] = xfer(0xFF);
        }
        xfer(0xFF);                         /* CRC, not checked */
        xfer(0xFF);
        digitalWrite(_cs, HIGH); xfer(0xFF);
        _err = 0;
        return true;
    }
    return false;
}

bool SDClass::writeBlock(uint32_t lba, const uint8_t *buf)
{
    if (!_begun) return false;

    uint32_t arg = _highCapacity ? lba : (lba << 9);
    if (cmd(24, arg, 0xFF) != 0x00) {
        digitalWrite(_cs, HIGH); xfer(0xFF);
        _err = 8;
        return false;
    }
    xfer(0xFF);                             /* one gap byte */
    xfer(0xFE);                             /* start token */
    for (uint16_t i = 0; i < 512; i++) {
        xfer(buf[i]);
    }
    xfer(0xFF);                             /* CRC */
    xfer(0xFF);

    uint8_t resp = xfer(0xFF);
    if ((resp & 0x1Fu) != 0x05u) {          /* data accepted */
        digitalWrite(_cs, HIGH); xfer(0xFF);
        _err = 9;
        return false;
    }
    /* busy: the card holds MISO low while programming */
    uint32_t guard = 0;
    while (xfer(0xFF) != 0xFF && guard++ < 200000u) {
    }
    digitalWrite(_cs, HIGH); xfer(0xFF);
    return true;
}

/* ------------------------------------------------------------------ */
/* FAT16 mount                                                         */
/* ------------------------------------------------------------------ */
bool SDClass::mountFat()
{
    uint8_t bs[512];
    if (!readBlock(0, bs)) {
        _err = 10;
        return false;
    }
    if (bs[510] != 0x55u || bs[511] != 0xAAu) {
        _err = 11;                          /* no boot signature */
        return false;
    }

    uint16_t bps = (uint16_t)(bs[11] | (bs[12] << 8));
    uint8_t  spc = bs[13];
    uint16_t rsvd = (uint16_t)(bs[14] | (bs[15] << 8));
    uint8_t  nfat = bs[16];
    uint16_t rootEnt = (uint16_t)(bs[17] | (bs[18] << 8));
    uint16_t totSec16 = (uint16_t)(bs[19] | (bs[20] << 8));
    uint32_t totSec32 = (uint32_t)(bs[32] | (bs[33] << 8) | (bs[34] << 16) | ((uint32_t)bs[35] << 24));
    uint16_t fatSz = (uint16_t)(bs[22] | (bs[23] << 8));

    if (bps != 512u || spc == 0u || nfat == 0u || fatSz == 0u) {
        _err = 12;
        return false;
    }

    _sectorSize = bps;
    _secPerClus = spc;
    _fatLba  = rsvd;
    _rootLba = rsvd + (uint32_t)nfat * fatSz;
    _rootEntries = rootEnt;
    _dataLba = _rootLba + ((uint32_t)rootEnt * 32u + 511u) / 512u;
    _blocks = totSec16 ? totSec16 : totSec32;

    uint32_t dataSectors = _blocks - _dataLba;
    _clusters = dataSectors / spc;

    if (_clusters < 4085u || _clusters >= 65525u) {
        _err = 13;                          /* not a FAT16 volume */
        return false;
    }

    _fatCacheValid = false;
    _mounted = true;
    return true;
}

bool SDClass::readClusterSector(uint32_t cluster, uint16_t index, uint8_t *buf)
{
    uint32_t lba = _dataLba + (cluster - 2u) * _secPerClus + index;
    return readBlock(lba, buf);
}

/* ------------------------------------------------------------------ */
/* SdFile                  /* ------------------------------------------------------------------ */
/* SdFile                                                              */
/* ------------------------------------------------------------------ */
SdFile::SdFile()
    : _first(0), _pos(0), _size(0), _bufSec(0), _open(false), _bufValid(false)
{
    _buf[0] = 0;
    _name[0] = 0;
}

/* cluster chain walk: fileSec -> (cluster, sector in cluster) */
bool sd_walk(SDClass &fs, uint32_t first, uint32_t fileSec,
                    uint32_t &cluster, uint16_t &secInCluster)
{
    cluster = first;
    uint32_t steps = fileSec / fs._secPerClus;
    secInCluster = (uint16_t)(fileSec % fs._secPerClus);

    for (uint32_t i = 0; i < steps; i++) {
        uint32_t fatIndex = (cluster << 1);
        uint32_t lba = fs._fatLba + (fatIndex >> 9);
        uint16_t off = (uint16_t)(fatIndex & 511u);
        if (!fs._fatCacheValid || fs._fatCacheLba != lba) {
            if (!fs.readBlock(lba, fs._fatCache)) return false;
            fs._fatCacheLba = lba;
            fs._fatCacheValid = true;
        }
        uint16_t next = (uint16_t)(fs._fatCache[off] | (fs._fatCache[off + 1] << 8));
        if (next >= 0xFFF8u) return false;
        cluster = next;
    }
    return true;
}

bool SdFile::loadSector(uint32_t fileSec)
{
    uint32_t cluster;
    uint16_t secInCluster;
    if (!sd_walk(SD, _first, fileSec, cluster, secInCluster)) return false;
    if (!SD.readClusterSector(cluster, secInCluster, _buf)) return false;
    _bufSec = fileSec;
    _bufValid = true;
    return true;
}

void SdFile::close()
{
    _open = false;
    _bufValid = false;
}

bool SdFile::seek(uint32_t pos)
{
    if (!_open || pos > _size) return false;
    _pos = pos;
    return true;
}

int SdFile::read()
{
    if (!_open || _pos >= _size) return -1;

    uint32_t sec = _pos >> 9;
    if (!_bufValid || _bufSec != sec) {
        if (!loadSector(sec)) return -1;
    }
    return (int)_buf[_pos++ & 511u];
}

size_t SdFile::read(void *dst, size_t len)
{
    uint8_t *p = (uint8_t *)dst;
    size_t n = 0;
    while (n < len) {
        int v = read();
        if (v < 0) break;
        p[n++] = (uint8_t)v;
    }
    return n;
}

/* ------------------------------------------------------------------ */
/* directory lookup                                                    */
/* ------------------------------------------------------------------ */
static void sd_83(const uint8_t *e, char *out)
{
    int n = 0;
    for (int i = 0; i < 8; i++) {
        if (e[i] == ' ') break;
        out[n++] = (char)e[i];
    }
    if (e[8] != ' ') {
        out[n++] = '.';
        for (int i = 8; i < 11; i++) {
            if (e[i] == ' ') break;
            out[n++] = (char)e[i];
        }
    }
    out[n] = 0;
}

static void sd_upper(const char *in, char *out, int max)
{
    int n = 0;
    if (*in == '/') in++;
    while (*in && n < max - 1) {
        char c = *in++;
        if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
        out[n++] = c;
    }
    out[n] = 0;
}

SdFile SDClass::open(const char *path)
{
    SdFile f;
    if (!_mounted) return f;

    char want[13];
    sd_upper(path, want, sizeof(want));

    uint32_t total = ((uint32_t)_rootEntries + 15u) / 16u;   /* 16 entries per sector */
    uint8_t buf[512];
    for (uint32_t s = 0; s < total; s++) {
        if (!readBlock(_rootLba + s, buf)) return f;
        for (uint16_t e = 0; e < 16; e++) {
            const uint8_t *p = &buf[e * 32];
            if (p[0] == 0x00u) return f;                 /* end of directory */
            if (p[0] == 0xE5u) continue;                 /* deleted */
            if ((p[11] & 0x0Fu) != 0u) continue;         /* LFN slot */
            if ((p[11] & 0x10u) != 0u) continue;         /* subdirectory */

            char name[13];
            sd_83(p, name);
            bool same = true;
            for (int i = 0; want[i] || name[i]; i++) {
                if (want[i] != name[i]) { same = false; break; }
            }
            if (!same) continue;

            f._first = (uint32_t)(p[26] | (p[27] << 8) |
                                  (p[20] << 16) | ((uint32_t)p[21] << 24));
            f._size  = (uint32_t)(p[28] | (p[29] << 8) |
                                  (p[30] << 16) | ((uint32_t)p[31] << 24));
            f._pos = 0;
            f._bufValid = false;
            f._open = true;
            for (int i = 0; i < 13; i++) f._name[i] = name[i];
            return f;
        }
    }
    return f;
}

bool SDClass::exists(const char *path)
{
    return open(path).isOpen();
}

int SDClass::listRoot(char (*names)[13], int max)
{
    if (!_mounted || max <= 0) return 0;

    int n = 0;
    uint32_t total = ((uint32_t)_rootEntries + 15u) / 16u;
    uint8_t buf[512];
    for (uint32_t s = 0; s < total && n < max; s++) {
        if (!readBlock(_rootLba + s, buf)) break;
        for (uint16_t e = 0; e < 16 && n < max; e++) {
            const uint8_t *p = &buf[e * 32];
            if (p[0] == 0x00u) return n;
            if (p[0] == 0xE5u) continue;
            if ((p[11] & 0x0Fu) != 0u) continue;
            if ((p[11] & 0x10u) != 0u) continue;
            sd_83(p, names[n]);
            n++;
        }
    }
    return n;
}

/* SdFile needs to see SDClass's private cache members */