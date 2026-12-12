/*
  SSD1327.h — driver for 128x128 SSD1327 panels, 4 bits per pixel (16 greys).

  This is the C++ counterpart of the Rust `edrv-ssd1327` crate: the same
  command sequence, the same framebuffer contract.  The one difference is
  memory: a 128x128 Gray4 frame is 8 KiB and this MCU has 8 KiB of RAM, so
  `writeFramebuffer()` takes a drawing function instead of a finished buffer
  and runs it once per 32-row band, streaming each band to the panel.  The
  controller is addressed once per frame over the whole 128x128 window, so the
  bytes arrive at the panel exactly as one contiguous 8 KiB write.

      static void scene(Canvas &fb, int32_t frame) {
        fb.clear(Gray4::BLACK);
        fb.draw(Rectangle(Point(2, 2), Size(124, 124)),
                PrimitiveStyle::withStroke(Gray4::WHITE, 2));
      }

      display.begin();
      display.writeFramebuffer(scene, frame);

  Wiring (SPI1 defaults): SCK = PA05, MOSI = PA07, plus any GPIO for CS, DC,
  RST.  MISO is not used.
*/

#ifndef SSD1327_H
#define SSD1327_H

#include <Arduino.h>
#include <SPI.h>

#include <EGFX.h>

/* bit-banged transport pins (only used when SSD1327_BITBANG is defined); the
   sketch may move them with setBitBangPins() before begin() */
#ifndef SSD1327_BB_SCK
#define SSD1327_BB_SCK 2
#endif
#ifndef SSD1327_BB_MOSI
#define SSD1327_BB_MOSI 3
#endif

class SSD1327 {
public:
  enum : uint8_t {
    Width      = 128,
    Height     = 128,
    BandHeight = 32,     /* rows per band, and there are two band buffers of
                            2 KiB each.  Four passes per frame cost a little
                            scene setup, but the second buffer is what lets the
                            DMA send band n while band n+1 is being drawn, so
                            the whole 2 KiB shift hides behind the renderer.
                            16 (1 KiB x2) also works if RAM gets tight. */
    Bands      = Height / BandHeight,
  };

  /* called once per band with a canvas clipped to that band */
  typedef void (*DrawFn)(Canvas &fb, int32_t arg);

  SSD1327(uint8_t cs, uint8_t dc, uint8_t rst)
      : _cs(cs), _dc(dc), _rst(rst),
        _bbSck(SSD1327_BB_SCK), _bbMosi(SSD1327_BB_MOSI),
        _hz(20000000UL), _begun(false) {}

  /* choose the bit-banged SCK / MOSI pins (SSD1327_BITBANG builds only) */
  void setBitBangPins(uint8_t sck, uint8_t mosi) { _bbSck = sck; _bbMosi = mosi; }

  /* hardware reset + init; spiHz is the requested SCK (the core picks the
     fastest prescaler below it, 24 MHz being the ceiling) */
  void begin(uint32_t spiHz = 20000000UL);

  void setContrast(uint8_t level);        /* 0x81, 0..255 */
  void displayOn(bool on);                /* 0xAF / 0xAE */
  void allOn(bool on);                    /* 0xA5 / 0xA6, ignore GDDRAM */
  void setRemap(uint8_t value);           /* 0xA0, address increment + scan */
  void setBoostConverter(bool on);        /* 0xB5, module charge pump enable */
  void setDisplayClock(uint8_t value);    /* 0xB3, high nibble osc, low div */

  /* render one frame; fn runs Bands (4) times, once per 32-row band */
  void writeFramebuffer(DrawFn fn, int32_t arg = 0);

  /* Dirty-rectangle update: render and send only the bands whose bit is set in
     `mask` (bit 0 = rows 0..31, bit 3 = rows 96..127).  Bands left out keep
     whatever GDDRAM already holds, so a strip that did not change costs neither
     render time nor SPI time.  The address window is re-issued per band because
     the data stream is no longer one contiguous 8 KiB run, and each band is
     handed to the SPI's DMA so the next band can be drawn meanwhile. */
  void writeFramebufferMasked(DrawFn fn, int32_t arg, uint8_t mask);

  /* fill the whole panel with one grey level */
  void clear(Gray4 c = Gray4(Gray4::BLACK));

  /* write the same frame with one of two GDDRAM write sequences; used to
     reason about address-counter behaviour on a given module */
  void writeFramebufferMode(DrawFn fn, uint8_t mode, int32_t arg = 0);
  void writeRowByRow(DrawFn fn, int32_t arg = 0);

  /* 0xA8 mux ratio + 0xA2 display offset: set both, the panel needs a matching pair */
  void setMux(uint8_t mux, uint8_t offset);

  /* debug: stream n bytes of one value, to probe how big the GDDRAM is */
  void demoFill(uint32_t n, uint8_t v);

  /* debug: stream a full frame where only GDDRAM row `row` is lit.
     Bypasses Canvas entirely so driver and renderer can be told apart. */
  void demoRow(uint8_t row);

private:
  /* a transaction is one CS# pulse; the module latches D/C# when CS# falls, so
     D/C# is chosen before the pulse and left alone inside it */
  void beginCmd();
  void beginData();
  void endTx();
  void cmd(uint8_t c);
  void dat(uint8_t d);
  void busByte(uint8_t v);
  void busWrite(const uint8_t *p, uint16_t n);
  uint8_t  _cs, _dc, _rst;
  uint8_t  _bbSck, _bbMosi;
  uint32_t _hz;
  bool     _begun;
  Canvas   _canvas;
  /* two ping-pong band buffers: the DMA owns one while the CPU fills the
     other (band n uses bank n&1, and band n-1 was already sent before it) */
  uint8_t  _buf[(Width / 2) * BandHeight * 2];
  uint8_t *bank(uint8_t b) { return _buf + (uint16_t)(b & 1) * ((Width / 2) * BandHeight); }
};

#endif /* SSD1327_H */
