/*
  EGFX.h — a small embedded-graphics style drawing layer for 4-bit greyscale
  displays.  This is the C++ counterpart of the `embedded-graphics` crate the
  Rust sketch used: Gray4 colours, Point/Size, primitives carrying a
  PrimitiveStyle (fill or stroke), and a Canvas that plays the role of
  `Framebuffer<Gray4, _, LittleEndian, 128, 128>`.

  The one difference is memory.  A 128x128 Gray4 frame is 8 KiB and this MCU
  has 8 KiB of RAM, so the canvas is not a flat buffer: it is attached to one
  8-line band of the panel's buffer at a time, and everything drawn outside
  that band is clipped.  Drawing the same scene once per band reproduces the
  full frame.

  Pixel packing follows embedded-graphics' LittleEndian order: the first
  (left) pixel of a byte sits in the low nibble.
*/

#ifndef EGFX_H
#define EGFX_H

#include <stdint.h>

struct Point {
  int16_t x, y;
  constexpr Point(int16_t px = 0, int16_t py = 0) : x(px), y(py) {}
};

struct Size {
  int16_t w, h;
  constexpr Size(int16_t sw = 0, int16_t sh = 0) : w(sw), h(sh) {}
};

struct Gray4 {
  enum : uint8_t { BLACK = 0, WHITE = 15 };

  uint8_t v;

  constexpr Gray4() : v(0) {}
  constexpr Gray4(uint8_t g) : v((uint8_t)(g & 0x0F)) {}

  uint8_t value() const { return v; }
};

struct PrimitiveStyle {
  Gray4   stroke;
  uint8_t strokeWidth;      /* 0 = no stroke */
  Gray4   fill;
  bool    hasFill;

  constexpr PrimitiveStyle() : stroke(0), strokeWidth(0), fill(0), hasFill(false) {}

  static constexpr PrimitiveStyle withStroke(Gray4 c, uint8_t width) {
    return PrimitiveStyle(c, width, Gray4(0), false);
  }
  static constexpr PrimitiveStyle withFill(Gray4 c) {
    return PrimitiveStyle(Gray4(0), 0, c, true);
  }

public:
  constexpr PrimitiveStyle(Gray4 s, uint8_t w, Gray4 f, bool fill)
      : stroke(s), strokeWidth(w), fill(f), hasFill(fill) {}
};

struct Rectangle {
  Point topLeft;
  Size  size;
  constexpr Rectangle(Point p, Size s) : topLeft(p), size(s) {}
};

struct Circle {
  Point   topLeft;
  int16_t diameter;
  constexpr Circle(Point p, int16_t d) : topLeft(p), diameter(d) {}
};

struct Triangle {
  Point a, b, c;
  constexpr Triangle(Point pa, Point pb, Point pc) : a(pa), b(pb), c(pc) {}
};

struct Line {
  Point a, b;
  constexpr Line(Point pa, Point pb) : a(pa), b(pb) {}
};

class Canvas {
public:
  Canvas() : _buf(0), _top(0), _height(0), _width(0), _stride(0), _ystep(1), _transposed(false) {}

  /* Bind to one band of the display buffer.

     `ystep` is 1 for a normal band of consecutive image rows.  The SSD1327
     with COM split odd/even enabled stores the panel in two banks 64 rows
     apart, so one contiguous stretch of GDDRAM covers every *second* image
     row; a band then binds to top = first row, height = rows, ystep = 2. */
  void attach(uint8_t *buf, int16_t top, int16_t height, int16_t width,
              int8_t ystep = 1) {
    _buf    = buf;
    _top    = top;
    _height = height;
    _width  = width;
    _stride = (int16_t)(width / 2);
    _ystep  = ystep < 1 ? 1 : ystep;
    _transposed = false;
  }

  /* bind to a band of COLUMNS for panels whose GDDRAM is column major:
     the buffer holds `cols` columns of `rows` pixels, two pixels per byte,
     and the drawing coordinates stay (x = horizontal, y = vertical). */
  void attachColumns(uint8_t *buf, int16_t x0, int16_t cols, int16_t rows) {
    _buf    = buf;
    _top    = x0;
    _height = cols;
    _width  = rows;
    _stride = (int16_t)(rows / 2);
    _ystep  = 1;
    _transposed = true;
  }

  int16_t top() const    { return _top; }
  int16_t height() const { return _height; }
  int16_t width() const  { return _width; }

  /* Does the row range [y0, y1] touch this band at all?  A frame is drawn
     once per band, so a primitive that answers "no" costs one compare instead
     of being walked pixel by pixel in every band it does not reach. */
  bool bandRows(int16_t y0, int16_t y1) const {
    return !(y1 < _top || y0 >= (int16_t)(_top + _height * _ystep));
  }

  /* Row `y` belongs to this band: gives its index inside the band buffer.
     Returns false when the row is outside the band or skipped by ystep. */
  bool rowOf(int16_t y, int16_t *idx) const {
    int16_t dy = (int16_t)(y - _top);
    if (dy < 0) return false;
    if (_ystep > 1) {
      if (dy % _ystep) return false;
      dy = (int16_t)(dy / _ystep);
    }
    if (dy >= _height) return false;
    *idx = dy;
    return true;
  }

  void clear(Gray4 c);

  /* Locate the byte holding (x, y) and which nibble it is.  False when the
     pixel is outside this band.  pixel() and blend() are the only users; the
     compiler folds the whole thing into a handful of instructions. */
  inline bool cell(int16_t x, int16_t y, uint8_t **pp, bool *low) const {
    if (!_buf) return false;
    if ((uint16_t)y >= (uint16_t)_width) return false;

    if (_transposed) {
      if (x < _top || x >= (int16_t)(_top + _height)) return false;
      *pp  = &_buf[(uint16_t)(x - _top) * (uint16_t)_stride + (uint16_t)(y >> 1)];
      *low = (y & 1) != 0;
      return true;
    }

    if ((uint16_t)x >= (uint16_t)_width) return false;
    int16_t idx;
    if (_ystep == 1) {
      int16_t dy = (int16_t)(y - _top);
      if ((uint16_t)dy >= (uint16_t)_height) return false;
      idx = dy;
    } else if (!rowOf(y, &idx)) {
      return false;
    }
    *pp  = &_buf[(uint16_t)idx * (uint16_t)_stride + (uint16_t)(x >> 1)];
    *low = (x & 1) != 0;
    return true;
  }

  /* pixel is the hottest call in the whole library: drawing a full frame
     means one call per dot and this core has no instruction cache to hide a
     call/return pair behind, so the body lives here and inlines into every
     primitive.  The common case (a normal band, ystep 1) is a subtract, a
     compare and one nibble store. */
  inline void pixel(int16_t x, int16_t y, Gray4 c) {
    uint8_t *p;
    bool low;
    if (!cell(x, y, &p, &low)) return;
    const uint8_t g = c.v;
    if (low) *p = (uint8_t)((*p & 0xF0) | g);
    else     *p = (uint8_t)((*p & 0x0F) | (g << 4));
  }

  /* Overlay dot that has to stay visible on top of anything: reads the nibble
     already there and writes black or white, whichever contrasts more.  One
     cell() lookup, so it costs the same as pixel() and needs no backing
     rectangle behind the text. */
  inline void pixelContrast(int16_t x, int16_t y) {
    uint8_t *p;
    bool low;
    if (!cell(x, y, &p, &low)) return;
    const uint8_t cur = low ? (uint8_t)(*p & 0x0F) : (uint8_t)(*p >> 4);
    const uint8_t out = (cur >= 8) ? 0 : 15;
    if (low) *p = (uint8_t)((*p & 0xF0) | out);
    else     *p = (uint8_t)((*p & 0x0F) | (uint8_t)(out << 4));
  }
  /* Anti-aliased plot: `a` is the coverage of the dot, 0 (nothing) to 15
     (fully lit).  A 4 bpp panel has 16 levels, so coverage maps straight
     onto the stored grey - no dithering needed. */
  inline void blend(int16_t x, int16_t y, Gray4 c, uint8_t a) {
    if (a == 0) return;
    if (a >= 15) { pixel(x, y, c); return; }

    uint8_t *p;
    bool low;
    if (!cell(x, y, &p, &low)) return;

    const int cur = low ? (*p & 0x0F) : (*p >> 4);
    const int d   = (int)c.v - cur;
    int out = cur + ((d * (int)a * 17 + 128) >> 8);   /* d*a/15, in 0..15 */
    if (out < 0) out = 0;
    else if (out > 15) out = 15;

    if (low) *p = (uint8_t)((*p & 0xF0) | (uint8_t)out);
    else     *p = (uint8_t)((*p & 0x0F) | ((uint8_t)out << 4));
  }
  void hline(int16_t x, int16_t y, int16_t w, Gray4 c);
  void vline(int16_t x, int16_t y, int16_t h, Gray4 c);
  void fillRect(int16_t x, int16_t y, int16_t w, int16_t h, Gray4 c);

  void draw(const Rectangle &r, const PrimitiveStyle &s);
  void draw(const Circle &c, const PrimitiveStyle &s);
  void draw(const Triangle &t, const PrimitiveStyle &s);
  void draw(const Line &l, const PrimitiveStyle &s);

public:
  void strokeRect(int16_t x, int16_t y, int16_t w, int16_t h, int16_t t, Gray4 c);
  void fillCircle(int16_t cx, int16_t cy, int16_t r, Gray4 c);
  void strokeCircle(int16_t cx, int16_t cy, int16_t r, int16_t t, Gray4 c);
  void thickLine(int16_t x0, int16_t y0, int16_t x1, int16_t y1, int16_t t, Gray4 c);

  /* ---- anti-aliased primitives -------------------------------------
     Same shapes, but every edge pixel is blended by its coverage, so a
     diagonal or an arc uses the 16 grey levels to fake sub-pixel position.
     One pixel wider than the hard-edged versions, one blend more per edge. */
  void aaLine(int16_t x0, int16_t y0, int16_t x1, int16_t y1, int16_t t, Gray4 c);
  void aaDisc(int16_t cx, int16_t cy, int16_t r, Gray4 c);
  void aaRing(int16_t cx, int16_t cy, int16_t r, int16_t t, Gray4 c);

  /* horizontal span with fractional ends (Q8), used by the polygon fill.
     `s` scales the coverage (256 = full) so a shape can be accumulated from
     two half-height sub-rows and still reach grey 15. */
  void aaSpan(int32_t x0q, int32_t x1q, int16_t y, Gray4 c, uint16_t s = 256);

  uint8_t *_buf;
  int16_t  _top, _height, _width, _stride;
  int8_t   _ystep;
  bool     _transposed;
};

#endif /* EGFX_H */

