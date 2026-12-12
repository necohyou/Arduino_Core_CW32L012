/*
  SSD1327.cpp — driver for 128x128 SSD1327 panels, 4 bits per pixel.

  Command sequence and framebuffer contract follow the Rust `edrv-ssd1327`
  crate used by the RP2040 reference firmware:

    - the whole 128x128 window is addressed once per frame (0x15 0x00 0x3F,
      0x75 0x00 0x7F) and the four 32-row bands are then streamed back to back
      as one contiguous 8 KiB write; writeFramebuffer() sends no command of its
      own.  writeFramebufferMasked() re-issues the window per band, because a
      band that is skipped would otherwise leave the address counter out of
      step with the next one.
    - command arguments travel in the same transaction as their command, and
      pixel data travels in a transaction of its own.

  Transactions matter: this module latches D/C# on the falling edge of CS#.
  Changing D/C inside a transaction has no effect, so a frame whose DC was
  raised after CS# fell is received as 8 KiB of commands and simply vanishes.
  Every function below therefore chooses D/C before asserting CS#.

  Pixel packing: two pixels per byte, the left (even) pixel in the high nibble,
  which is what `Framebuffer<Gray4, _, BigEndian, 128, 128>` produces.
*/

#include "SSD1327.h"

/* ------------------------------------------------------------------ */
/* transport                                                          */
/*                                                                    */
/* By default the core's SPI peripheral carries the traffic.  Defining  */
/* SSD1327_BITBANG drives the same pins by hand instead, which is the   */
/* way to tell a panel problem apart from an SPI peripheral problem:    */
/* the init sequence, the address windows and the byte order stay the   */
/* same, only the wire timing changes.                                  */
/* ------------------------------------------------------------------ */
#if defined(SSD1327_BITBANG)
  #ifndef SSD1327_BB_DELAY_US
  #define SSD1327_BB_DELAY_US 1
  #endif
  #ifndef SSD1327_BB_SCK
  #define SSD1327_BB_SCK 2
  #endif
  #ifndef SSD1327_BB_MOSI
  #define SSD1327_BB_MOSI 3
  #endif
  #define SSD_SPI_BEGIN()     ((void)0)
  #define SSD_SPI_BEGIN_TX()  ((void)0)
  #define SSD_SPI_END_TX()    ((void)0)
#else
  #define SSD_SPI_BEGIN()     SPI.begin()
  #define SSD_SPI_BEGIN_TX()  SPI.beginTransaction(SPISettings(_hz, MSBFIRST, SPI_MODE0))
  #define SSD_SPI_END_TX()    SPI.endTransaction()
#endif

void SSD1327::busByte(uint8_t v)
{
#if defined(SSD1327_BITBANG)
  for (uint8_t i = 0; i < 8; i++) {
    digitalWrite(_bbSck, LOW);
    digitalWrite(_bbMosi, (v & 0x80) ? HIGH : LOW);
    v <<= 1;
    delayMicroseconds(SSD1327_BB_DELAY_US);
    digitalWrite(_bbSck, HIGH);
    delayMicroseconds(SSD1327_BB_DELAY_US);
  }
#else
  SPI.transfer(v);
#endif
}

void SSD1327::busWrite(const uint8_t *p, uint16_t n)
{
#if defined(SSD1327_BITBANG)
  while (n--) busByte(*p++);
#else
  /* display data is write-only: the transmit-only burst keeps SCK busy
     instead of waiting for a byte's echo before queueing the next one */
  SPI.write(p, n);
#endif
}

/* D/C# is set up first and then given a microsecond to settle before CS# falls.
   On the modules that sample D/C# around the CS# edge, a D/C# transition in the
   same instant as the edge is a coin toss - which is exactly how a whole frame
   of pixel data ends up being eaten as commands. */
void SSD1327::beginCmd()
{
  digitalWrite(_dc, LOW);
  delayMicroseconds(1);
  digitalWrite(_cs, LOW);
}

void SSD1327::beginData()
{
  digitalWrite(_dc, HIGH);
  delayMicroseconds(1);
  digitalWrite(_cs, LOW);
}

void SSD1327::endTx()
{
  digitalWrite(_cs, HIGH);
}

/* Only valid inside an open command transaction: the arguments of a command
   are part of the command, so D/C# stays low for them as well. */
void SSD1327::cmd(uint8_t c) { busByte(c); }
void SSD1327::dat(uint8_t d) { busByte(d); }

void SSD1327::begin(uint32_t spiHz)
{
  _hz = spiHz;

  pinMode(_cs, OUTPUT);
  digitalWrite(_cs, HIGH);
  pinMode(_dc, OUTPUT);
  digitalWrite(_dc, LOW);
  pinMode(_rst, OUTPUT);
  digitalWrite(_rst, HIGH);

#if defined(SSD1327_BITBANG)
  pinMode(_bbSck, OUTPUT);
  digitalWrite(_bbSck, LOW);
  pinMode(_bbMosi, OUTPUT);
  digitalWrite(_bbMosi, LOW);
#endif
  SSD_SPI_BEGIN();
  SSD_SPI_BEGIN_TX();

  /* hardware reset: low for >= 10 us, then let the supply settle */
  digitalWrite(_rst, LOW);
  delay(10);
  digitalWrite(_rst, HIGH);
  delay(120);

  /* Byte-for-byte the sequence the RP2040 reference driver uses (edrv-ssd1327
     init()), which is known to bring this exact module up:

       AE / 15 00 3F / 75 00 7F   display off, full address window
       81 80                      contrast
       A0 51                      re-map: column remap, COM remap, COM split,
                                  horizontal address increment
       A1 00 / A2 00              start line, display offset
       A8 7F                      multiplex 1/128
       B1 11                      phase length
       B9                         linear grey scale table
       B3 00                      frame rate divider
       AB 01                      VDD regulator on
       B6 08 / BE 0F / BC 08      pre-charge and VCOMH
       D5 62                      function selection B
       FD 12                      command lock: unlock
       A4 / AF                    normal display, display on
       2E                         deactivate scroll

     Everything travels in one command transaction; the argument bytes are part
     of their command, so D/C# stays low for all of it. */
  beginCmd();
  cmd(0xAE);                        /* display off                     */
  cmd(0x15); dat(0x00); dat(0x3F);  /* 64 byte-columns = 128 pixels    */
  cmd(0x75); dat(0x00); dat(0x7F);  /* rows 0..127                     */
  cmd(0x81); dat(0x80);             /* contrast                        */
  cmd(0xA0); dat(0x51);             /* re-map                          */
  cmd(0xA1); dat(0x00);             /* display start line              */
  cmd(0xA2); dat(0x00);             /* display offset                  */
  cmd(0xA8); dat(0x7F);             /* multiplex ratio 1/128           */
  cmd(0xB1); dat(0x11);             /* phase length                    */
  cmd(0xB9);                        /* linear grey-scale table         */
  cmd(0xB3); dat(0x00);             /* frame rate divider              */
  cmd(0xAB); dat(0x01);             /* VDD regulator on                */
  cmd(0xB6); dat(0x08);             /* second pre-charge period        */
  cmd(0xBE); dat(0x0F);             /* VCOMH                           */
  cmd(0xBC); dat(0x08);             /* pre-charge voltage              */
  cmd(0xD5); dat(0x62);             /* function selection B            */
  cmd(0xFD); dat(0x12);             /* command lock: unlock            */
  cmd(0xA4);                        /* normal display                  */
  cmd(0xAF);                        /* display on                      */
  cmd(0x2E);                        /* deactivate scroll               */
  endTx();

  SSD_SPI_END_TX();
  delay(100);
  _begun = true;
  memset(_buf, 0, sizeof(_buf));
}

void SSD1327::setContrast(uint8_t level)
{
  SSD_SPI_BEGIN_TX();
  beginCmd();
  cmd(0x81); dat(level);
  endTx();
  SSD_SPI_END_TX();
}

void SSD1327::displayOn(bool on)
{
  SSD_SPI_BEGIN_TX();
  beginCmd();
  cmd(on ? 0xAF : 0xAE);
  endTx();
  SSD_SPI_END_TX();
}

/* 0xA5 forces every pixel on regardless of GDDRAM; 0xA4 returns to normal.
   (0xA6 would mean "entire display off", which blanks the panel until 0xA4.) */
void SSD1327::allOn(bool on)
{
  SSD_SPI_BEGIN_TX();
  beginCmd();
  cmd(on ? 0xA5 : 0xA4);
  endTx();
  SSD_SPI_END_TX();
}

void SSD1327::setRemap(uint8_t value)
{
  SSD_SPI_BEGIN_TX();
  beginCmd();
  cmd(0xA0); dat(value);
  endTx();
  SSD_SPI_END_TX();
}

/* mode 0: window once, then one 2 KiB data burst per band  (reference shape)
   mode 1: data only, no window command
   mode 2: window in every band
   mode 3: window + data in 128 B chunks                                     */
void SSD1327::writeFramebufferMode(DrawFn fn, uint8_t mode, int32_t arg)
{
  if (!fn) return;

  const uint16_t bandBytes = (uint16_t)(Width / 2) * BandHeight;

  SSD_SPI_BEGIN_TX();

  if (mode != 1) {
    beginCmd();
    if (mode == 2) {
      cmd(0x75); dat(0x00); dat(0x7F);
      cmd(0x15); dat(0x00); dat(0x3F);
    } else {
      cmd(0x15); dat(0x00); dat(0x3F);
      cmd(0x75); dat(0x00); dat(0x7F);
    }
    endTx();
  }

  for (uint8_t b = 0; b < Bands; b++) {
    uint8_t *buf = bank(b);
    memset(buf, 0, bandBytes);
    _canvas.attach(buf, (int16_t)b * BandHeight, BandHeight, Width, 1);
    fn(_canvas, arg);

    if (mode == 2) {
      beginCmd();
      cmd(0x15); dat(0x00); dat(0x3F);
      cmd(0x75); dat((uint8_t)(b * BandHeight)); dat((uint8_t)(b * BandHeight + BandHeight - 1));
      endTx();
    }

    beginData();
    if (mode == 3) {
      for (uint16_t k = 0; k < bandBytes; k += 128) busWrite(buf + k, 128);
    } else {
      busWrite(buf, bandBytes);
    }
    endTx();
  }

  SSD_SPI_END_TX();
}

/* Row-by-row: address every single row explicitly before writing its 64
   bytes.  Immune to address-counter drift, at the cost of two extra commands. */
void SSD1327::writeRowByRow(DrawFn fn, int32_t arg)
{
  if (!fn) return;

  SSD_SPI_BEGIN_TX();

  for (uint8_t b = 0; b < Bands; b++) {
    uint8_t *buf = bank(b);
    memset(buf, 0, (uint16_t)(Width / 2) * BandHeight);
    _canvas.attach(buf, (int16_t)b * BandHeight, BandHeight, Width, 1);
    fn(_canvas, arg);

    for (uint8_t r = 0; r < BandHeight; r++) {
      uint8_t y = (uint8_t)(b * BandHeight + r);
      beginCmd();
      cmd(0x75); dat(y); dat(y);
      cmd(0x15); dat(0x00); dat(0x2F);
      endTx();

      beginData();
      busWrite(buf + (uint16_t)r * (Width / 2), Width / 2);
      endTx();
    }
  }

  SSD_SPI_END_TX();
}

/* Raw GDDRAM flood, no canvas: N bytes of one value from the current address
   pointer.  Used to check the data path on its own. */
void SSD1327::demoFill(uint32_t n, uint8_t v)
{
  SSD_SPI_BEGIN_TX();
  beginData();
  for (uint32_t i = 0; i < n; i++) busByte(v);
  endTx();
  SSD_SPI_END_TX();
}

/* Light exactly one GDDRAM row, again without the canvas. */
void SSD1327::demoRow(uint8_t row)
{
  SSD_SPI_BEGIN_TX();

  beginCmd();
  cmd(0x75); dat(row); dat(row);
  cmd(0x15); dat(0x00); dat(0x2F);
  endTx();

  beginData();
  for (uint8_t i = 0; i < 64; i++) busByte(0xFF);
  endTx();

  SSD_SPI_END_TX();
}

void SSD1327::setMux(uint8_t mux, uint8_t offset)
{
  SSD_SPI_BEGIN_TX();
  beginCmd();
  cmd(0xA8); dat(mux);
  cmd(0xA2); dat(offset);
  endTx();
  SSD_SPI_END_TX();
}

void SSD1327::setBoostConverter(bool on)
{
  SSD_SPI_BEGIN_TX();
  beginCmd();
  cmd(0xB5); dat(on ? 0x03 : 0x00);
  endTx();
  SSD_SPI_END_TX();
}

void SSD1327::setDisplayClock(uint8_t value)
{
  SSD_SPI_BEGIN_TX();
  beginCmd();
  cmd(0xB3); dat(value);
  endTx();
  SSD_SPI_END_TX();
}

static void clearScene(Canvas &fb, int32_t arg)
{
  fb.clear(Gray4((uint8_t)arg));
}

void SSD1327::writeFramebuffer(DrawFn fn, int32_t arg)
{
  if (!fn) return;

  /* The window was set once in begin(): after a full 8 KiB frame the address
     counter is back at the window start, so a frame is one data transaction
     with no command in between - the same shape the reference driver writes. */
  const uint16_t bandBytes = (uint16_t)(Width / 2) * BandHeight;   /* 2 KiB */

  SSD_SPI_BEGIN_TX();
  beginData();

  for (uint8_t band = 0; band < Bands; band++) {
    memset(_buf, 0, bandBytes);
    _canvas.attach(_buf, (int16_t)(band * BandHeight), BandHeight, Width, 1);
    fn(_canvas, arg);
    busWrite(_buf, bandBytes);
  }

  endTx();
  SSD_SPI_END_TX();
}

void SSD1327::writeFramebufferMasked(DrawFn fn, int32_t arg, uint8_t mask)
{
  if (!fn || mask == 0) return;

  const uint16_t bandBytes = (uint16_t)(Width / 2) * BandHeight;   /* 2 KiB */

  SSD_SPI_BEGIN_TX();

  bool pending = false;         /* bandBytes are in flight on the DMA channel */

  /* Software pipeline: draw band n into one bank, and only then wait for the
     DMA of band n-1 (it holds the other bank).  The render loop is three to
     five times longer than the 2 KiB shift, so the transfer costs nothing. */
  for (uint8_t band = 0; band < Bands; band++) {
    if (!(mask & (uint8_t)(1u << band))) continue;      /* keep old GDDRAM */

    uint8_t *buf = bank(band);

    memset(buf, 0, bandBytes);
    _canvas.attach(buf, (int16_t)(band * BandHeight), BandHeight, Width, 1);
    fn(_canvas, arg);

    if (pending) {                                      /* previous band done */
      SPI.dmaWait();
      endTx();
      pending = false;
    }

    beginCmd();
    cmd(0x15); dat(0x00); dat(0x3F);                    /* 64 byte-columns */
    cmd(0x75); dat((uint8_t)(band * BandHeight));
               dat((uint8_t)(band * BandHeight + BandHeight - 1));
    endTx();

    beginData();
    if (!SPI.writeDma(buf, bandBytes)) busWrite(buf, bandBytes);  /* no DMA fallback */
    pending = true;
  }

  if (pending) { SPI.dmaWait(); endTx(); }

  SSD_SPI_END_TX();
}

void SSD1327::clear(Gray4 c)
{
  writeFramebuffer(clearScene, c.v);
}
