#include "EGFX.h"

#include <string.h>

/* ------------------------------------------------------------------ */
/* raster helpers                                                     */
/* ------------------------------------------------------------------ */

void Canvas::clear(Gray4 c)
{
  if (!_buf) return;
  memset(_buf, (int)(uint8_t)((c.v << 4) | c.v), (size_t)_stride * (size_t)_height);
}

void Canvas::hline(int16_t x, int16_t y, int16_t w, Gray4 c)
{
  if (w <= 0) return;
  if (_transposed) {
    for (int16_t i = 0; i < w; i++) pixel((int16_t)(x + i), y, c);
    return;
  }
  int16_t idx;
  if (!rowOf(y, &idx)) return;

  int16_t x0 = x < 0 ? 0 : x;
  int16_t x1 = (int16_t)(x + w);
  if (x1 > _width) x1 = _width;
  if (x0 >= x1) return;

  uint8_t *row = &_buf[(uint16_t)idx * (uint16_t)_stride];
  uint8_t  g   = c.v;
  int16_t  i   = x0;

  if (i & 1) {                                   /* unaligned first pixel */
    uint8_t *p = &row[i >> 1];
    *p = (uint8_t)((*p & 0xF0) | g);
    i++;
  }
  uint8_t both = (uint8_t)((g << 4) | g);
  for (; i + 1 < x1; i += 2) row[i >> 1] = both;
  if (i < x1) {
    uint8_t *p = &row[i >> 1];
    *p = (uint8_t)((*p & 0x0F) | (g << 4));
  }
}

void Canvas::vline(int16_t x, int16_t y, int16_t h, Gray4 c)
{
  if (h <= 0) return;
  if ((uint16_t)x >= (uint16_t)_width) return;

  if (_transposed) {
    int16_t y0 = y < 0 ? 0 : y;
    int16_t y1 = (int16_t)(y + h);
    if (y1 > _width) y1 = _width;
    if (x < _top || x >= (int16_t)(_top + _height)) return;
    uint8_t *p = &_buf[(uint16_t)(x - _top) * (uint16_t)_stride];
    uint8_t  g = c.v;
    for (int16_t j = y0; j < y1; j++) {
      uint8_t *q = &p[j >> 1];
      if (j & 1) *q = (uint8_t)((*q & 0x0F) | (g << 4));
      else       *q = (uint8_t)((*q & 0xF0) | g);
    }
    return;
  }

  int16_t bandEnd = (int16_t)(_top + _height * _ystep);
  int16_t y0 = y < _top ? _top : y;
  int16_t y1 = (int16_t)(y + h);
  if (y1 > bandEnd) y1 = bandEnd;
  for (int16_t j = y0; j < y1; j++) pixel(x, j, c);
}

void Canvas::fillRect(int16_t x, int16_t y, int16_t w, int16_t h, Gray4 c)
{
  if (w <= 0 || h <= 0) return;
  int16_t bandEnd = (int16_t)(_top + _height * _ystep);
  int16_t y0 = y < _top ? _top : y;
  int16_t y1 = (int16_t)(y + h);
  if (y1 > bandEnd) y1 = bandEnd;
  for (int16_t j = y0; j < y1; j++) hline(x, j, w, c);
}

void Canvas::strokeRect(int16_t x, int16_t y, int16_t w, int16_t h,
                        int16_t t, Gray4 c)
{
  if (w <= 0 || h <= 0 || t <= 0) return;
  if (t * 2 >= h || t * 2 >= w) { fillRect(x, y, w, h, c); return; }
  fillRect(x, y, w, t, c);
  fillRect(x, (int16_t)(y + h - t), w, t, c);
  fillRect(x, (int16_t)(y + t), t, (int16_t)(h - 2 * t), c);
  fillRect((int16_t)(x + w - t), (int16_t)(y + t), t, (int16_t)(h - 2 * t), c);
}

void Canvas::fillCircle(int16_t cx, int16_t cy, int16_t r, Gray4 c)
{
  if (r <= 0) return;
  if (!bandRows((int16_t)(cy - r), (int16_t)(cy + r))) return;
  int32_t r2 = (int32_t)r * r;
  for (int16_t dy = -r; dy <= r; dy++) {
    int16_t dx = 0;
    while ((int32_t)(dx + 1) * (dx + 1) + (int32_t)dy * dy <= r2) dx++;
    hline((int16_t)(cx - dx), (int16_t)(cy + dy), (int16_t)(2 * dx + 1), c);
  }
}

void Canvas::strokeCircle(int16_t cx, int16_t cy, int16_t r, int16_t t, Gray4 c)
{
  if (r <= 0 || t <= 0) return;
  if (!bandRows((int16_t)(cy - r), (int16_t)(cy + r))) return;
  for (int16_t rr = (int16_t)(r - t + 1); rr <= r; rr++) {
    if (rr <= 0) continue;
    int16_t x = rr, y = 0, err = (int16_t)(1 - rr);
    while (x >= y) {
      pixel((int16_t)(cx + x), (int16_t)(cy + y), c);
      pixel((int16_t)(cx + y), (int16_t)(cy + x), c);
      pixel((int16_t)(cx - y), (int16_t)(cy + x), c);
      pixel((int16_t)(cx - x), (int16_t)(cy + y), c);
      pixel((int16_t)(cx - x), (int16_t)(cy - y), c);
      pixel((int16_t)(cx - y), (int16_t)(cy - x), c);
      pixel((int16_t)(cx + y), (int16_t)(cy - x), c);
      pixel((int16_t)(cx + x), (int16_t)(cy - y), c);
      y++;
      if (err < 0) err = (int16_t)(err + 2 * y + 1);
      else { x--; err = (int16_t)(err + 2 * (y - x) + 1); }
    }
  }
}

void Canvas::thickLine(int16_t x0, int16_t y0, int16_t x1, int16_t y1,
                       int16_t t, Gray4 c)
{
  if (t <= 0) return;
  int16_t dx = (int16_t)(x1 > x0 ? x1 - x0 : x0 - x1);
  int16_t dy = (int16_t)(y1 > y0 ? y1 - y0 : y0 - y1);
  int16_t off = (int16_t)((t - 1) / 2);
  bool horizontalish = dx >= dy;

  /* reject the band before walking the line: a 105 px line lives in one or
     two bands, and the other six passes must not touch it */
  {
    int16_t lo = (int16_t)(y0 < y1 ? y0 : y1);
    int16_t hi = (int16_t)(y0 < y1 ? y1 : y0);
    if (horizontalish) {
      lo = (int16_t)(lo - off);
      hi = (int16_t)(hi + t - 1 - off);
    }
    if (!bandRows(lo, hi)) return;
  }

  if (dy == 0) {                    /* exactly horizontal: rows of hline */
    int16_t xa = (int16_t)(x0 < x1 ? x0 : x1);
    int16_t w  = (int16_t)(dx + 1);
    for (int16_t k = 0; k < t; k++) {
      hline(xa, (int16_t)(y0 + k - off), w, c);
    }
    return;
  }
  if (dx == 0) {                    /* exactly vertical: columns of vline */
    int16_t ya = (int16_t)(y0 < y1 ? y0 : y1);
    int16_t h  = (int16_t)(dy + 1);
    for (int16_t k = 0; k < t; k++) {
      vline((int16_t)(x0 + k - off), ya, h, c);
    }
    return;
  }

  for (int16_t k = 0; k < t; k++) {
    int16_t d = (int16_t)(k - off);
    int16_t ax = x0, ay = y0, bx = x1, by = y1;
    if (horizontalish) { ay = (int16_t)(ay + d); by = (int16_t)(by + d); }
    else               { ax = (int16_t)(ax + d); bx = (int16_t)(bx + d); }

    int16_t sx = (int16_t)(ax < bx ? 1 : -1);
    int16_t sy = (int16_t)(ay < by ? 1 : -1);
    int16_t err = (int16_t)(dx - dy);
    for (;;) {
      pixel(ax, ay, c);
      if (ax == bx && ay == by) break;
      int16_t e2 = (int16_t)(err * 2);
      if (e2 > -dy) { err = (int16_t)(err - dy); ax = (int16_t)(ax + sx); }
      if (e2 <  dx) { err = (int16_t)(err + dx); ay = (int16_t)(ay + sy); }
    }
  }
}

/* ------------------------------------------------------------------ */
/* primitives                                                         */
/* ------------------------------------------------------------------ */

void Canvas::draw(const Rectangle &r, const PrimitiveStyle &s)
{
  if (s.hasFill) fillRect(r.topLeft.x, r.topLeft.y, r.size.w, r.size.h, s.fill);
  if (s.strokeWidth > 0) {
    strokeRect(r.topLeft.x, r.topLeft.y, r.size.w, r.size.h, s.strokeWidth, s.stroke);
  }
}

void Canvas::draw(const Circle &c, const PrimitiveStyle &s)
{
  int16_t radius = (int16_t)(c.diameter / 2);
  int16_t cx = (int16_t)(c.topLeft.x + radius);
  int16_t cy = (int16_t)(c.topLeft.y + radius);

  if (s.hasFill) fillCircle(cx, cy, radius, s.fill);
  if (s.strokeWidth > 0) strokeCircle(cx, cy, radius, s.strokeWidth, s.stroke);
}

void Canvas::draw(const Line &l, const PrimitiveStyle &s)
{
  if (s.strokeWidth > 0) {
    thickLine(l.a.x, l.a.y, l.b.x, l.b.y, s.strokeWidth, s.stroke);
  }
}

void Canvas::draw(const Triangle &t, const PrimitiveStyle &s)
{
  if (s.hasFill) {
    int16_t minX = t.a.x, maxX = t.a.x, minY = t.a.y, maxY = t.a.y;
    if (t.b.x < minX) minX = t.b.x;
    if (t.c.x < minX) minX = t.c.x;
    if (t.b.x > maxX) maxX = t.b.x;
    if (t.c.x > maxX) maxX = t.c.x;
    if (t.b.y < minY) minY = t.b.y;
    if (t.c.y < minY) minY = t.c.y;
    if (t.b.y > maxY) maxY = t.b.y;
    if (t.c.y > maxY) maxY = t.c.y;

    if (minX < 0) minX = 0;
    if (maxX > _width - 1) maxX = (int16_t)(_width - 1);
    if (minY < _top) minY = _top;
    if (maxY > (int16_t)(_top + _height - 1)) maxY = (int16_t)(_top + _height - 1);

    int32_t e0 = (int32_t)(t.b.x - t.a.x), f0 = (int32_t)(t.b.y - t.a.y);
    int32_t e1 = (int32_t)(t.c.x - t.b.x), f1 = (int32_t)(t.c.y - t.b.y);
    int32_t e2 = (int32_t)(t.a.x - t.c.x), f2 = (int32_t)(t.a.y - t.c.y);

    for (int16_t y = minY; y <= maxY; y++) {
      for (int16_t x = minX; x <= maxX; x++) {
        int32_t w0 = e0 * (y - t.a.y) - f0 * (x - t.a.x);
        int32_t w1 = e1 * (y - t.b.y) - f1 * (x - t.b.x);
        int32_t w2 = e2 * (y - t.c.y) - f2 * (x - t.c.x);
        if ((w0 >= 0 && w1 >= 0 && w2 >= 0) ||
            (w0 <= 0 && w1 <= 0 && w2 <= 0)) {
          pixel(x, y, s.fill);
        }
      }
    }
  }
  if (s.strokeWidth > 0) {
    thickLine(t.a.x, t.a.y, t.b.x, t.b.y, s.strokeWidth, s.stroke);
    thickLine(t.b.x, t.b.y, t.c.x, t.c.y, s.strokeWidth, s.stroke);
    thickLine(t.c.x, t.c.y, t.a.x, t.a.y, s.strokeWidth, s.stroke);
  }
}

/* ------------------------------------------------------------------ */
/* anti-aliased rasterisers                                            */
/*                                                                     */
/* A 4 bpp panel has 16 grey levels per dot, so sub-pixel coverage can */
/* be stored instead of dithered: every primitive below measures how   */
/* much of a dot the ideal shape covers (0..15) and blends that value  */
/* into the buffer with Canvas::blend().  Cost is one extra read-      */
/* modify-write per edge dot; interiors still go through hline/pixel.  */
/* ------------------------------------------------------------------ */

#include <Arduino.h>   /* isqrt32() - the EAU hardware square root */

void Canvas::aaSpan(int32_t x0q, int32_t x1q, int16_t y, Gray4 c, uint16_t s)
{
  if (!bandRows(y, y)) return;
  if (x1q < x0q) { const int32_t t = x0q; x0q = x1q; x1q = t; }
  if (x0q < 0) x0q = 0;
  if (x1q > ((int32_t)_width << 8)) x1q = (int32_t)_width << 8;
  if (x1q <= x0q) return;

  const int16_t xl = (int16_t)(x0q >> 8);            /* dot under left end  */
  const int16_t xr = (int16_t)((x1q - 1) >> 8);      /* dot under right end */

  /* coverage in 0..256 per dot, then scaled by s/256 and collapsed to 4 bits */
  if (xl == xr) {
    blend(xl, y, c, (uint8_t)(((x1q - x0q) * 15U * s) >> 16));
    return;
  }

  blend(xl, y, c, (uint8_t)((((((int32_t)(xl + 1) << 8) - x0q) * 15U * s)) >> 16));
  blend(xr, y, c, (uint8_t)((((x1q - ((int32_t)xr << 8)) * 15U * s)) >> 16));

  if (xr - xl > 1) {
    if (s >= 256) {
      hline((int16_t)(xl + 1), y, (int16_t)(xr - xl - 1), c);
    } else {
      const uint8_t a = (uint8_t)((15U * s) >> 8);
      for (int16_t x = (int16_t)(xl + 1); x < xr; x++) blend(x, y, c, a);
    }
  }
}

/* A thick line as a swept box: walk the major axis, and at every step lay
   down the minor-axis extent [yf - half, yf + half] with the coverage of
   each row it touches.  `half` is scaled by len/dx so a 45-degree line is
   as wide as a horizontal one. */
void Canvas::aaLine(int16_t x0, int16_t y0, int16_t x1, int16_t y1, int16_t t, Gray4 c)
{
  if (t <= 0) return;

  const int16_t ymin = y0 < y1 ? y0 : y1;
  const int16_t ymax = y0 < y1 ? y1 : y0;
  if (!bandRows((int16_t)(ymin - t), (int16_t)(ymax + t))) return;

  int32_t dx = (int32_t)x1 - x0; if (dx < 0) dx = -dx;
  int32_t dy = (int32_t)y1 - y0; if (dy < 0) dy = -dy;
  if (dx == 0 && dy == 0) { blend(x0, y0, c, 15); return; }

  const uint32_t len = isqrt32((uint32_t)(dx * dx + dy * dy));

  if (dx >= dy) {
    if (x0 > x1) {
      int16_t s = x0; x0 = x1; x1 = s;
      s = y0; y0 = y1; y1 = s;
    }
    const int32_t half = (int32_t)t * 128 * (int32_t)len / dx;
    const int32_t grad = (int32_t)(y1 - y0) * 256 / dx;   /* Q8 rows / column */
    const int32_t ya0  = (((int32_t)y0) << 8) + 128 + grad / 2;

    /* Clip the walk to the rows this band owns.  A 100 px diagonal otherwise
       gets walked end to end in every band it crosses, spending most of its
       blends on rows this band will never store. */
    int16_t xa = x0, xb = x1;
    if (grad != 0) {
      const int32_t qlo = (((int32_t)_top - 1) << 8) - half;
      const int32_t qhi = (((int32_t)(_top + _height) + 1) << 8) + half;
      int32_t k1 = (qlo - ya0) / grad;
      int32_t k2 = (qhi - ya0) / grad;
      if (k1 > k2) { const int32_t s = k1; k1 = k2; k2 = s; }
      if (k1 > 0) xa = (int16_t)(x0 + k1);
      if (k2 < (int32_t)(x1 - x0)) xb = (int16_t)(x0 + k2);
      if (xa > x1 || xb < x0 || xa > xb) return;
    }

    int32_t yf = ya0 + grad * (int32_t)(xa - x0);
    for (int16_t x = xa; x <= xb; x++, yf += grad) {
      const int32_t q0 = yf - half;
      const int32_t q1 = yf + half;
      const int16_t r0 = (int16_t)(q0 >> 8);
      const int16_t r1 = (int16_t)((q1 - 1) >> 8);
      for (int16_t r = r0; r <= r1; r++) {
        int32_t lo = (int32_t)r << 8;
        int32_t hi = lo + 256;
        if (lo < q0) lo = q0;
        if (hi > q1) hi = q1;
        const int32_t cov = hi - lo;
        if (cov > 0) blend(x, r, c, (uint8_t)((cov * 15) >> 8));
      }
    }
  } else {
    if (y0 > y1) {
      int16_t s = y0; y0 = y1; y1 = s;
      s = x0; x0 = x1; x1 = s;
    }
    const int32_t half = (int32_t)t * 128 * (int32_t)len / dy;
    const int32_t grad = (int32_t)(x1 - x0) * 256 / dy;

    /* rows are the walk axis here, so the band clip is a plain clamp */
    int16_t ya = y0, yb = y1;
    if (ya < _top) ya = _top;
    if (yb > (int16_t)(_top + _height - 1)) yb = (int16_t)(_top + _height - 1);
    if (ya > y1 || yb < y0 || ya > yb) return;

    int32_t xf = ((int32_t)x0 << 8) + 128 + grad / 2 + grad * (int32_t)(ya - y0);
    for (int16_t y = ya; y <= yb; y++, xf += grad) {
      const int32_t q0 = xf - half;
      const int32_t q1 = xf + half;
      const int16_t c0 = (int16_t)(q0 >> 8);
      const int16_t c1 = (int16_t)((q1 - 1) >> 8);
      for (int16_t k = c0; k <= c1; k++) {
        int32_t lo = (int32_t)k << 8;
        int32_t hi = lo + 256;
        if (lo < q0) lo = q0;
        if (hi > q1) hi = q1;
        const int32_t cov = hi - lo;
        if (cov > 0) blend(k, y, c, (uint8_t)((cov * 15) >> 8));
      }
    }
  }
}
/* Filled disc.  Each row is sampled on two half-height sub-rows.  The part of
   the row both sub-rows agree on is solid (alpha 15); the thin band where
   only one of them reaches is drawn at half coverage.  That keeps the middle
   of the disc at full white while the top and bottom fade instead of ending
   in a flat cap. */
void Canvas::aaDisc(int16_t cx, int16_t cy, int16_t r, Gray4 c)
{
  if (r <= 0) return;
  if (!bandRows((int16_t)(cy - r), (int16_t)(cy + r))) return;

  const int32_t r2q = ((int32_t)r * r) << 16;        /* Q16 */
  const int32_t cc  = ((int32_t)cx << 8) + 128;      /* dot centres */

  int16_t ya = (int16_t)(cy - r), yb = (int16_t)(cy + r);
  if (ya < _top) ya = _top;
  if (yb > (int16_t)(_top + _height - 1)) yb = (int16_t)(_top + _height - 1);

  for (int16_t y = ya; y <= yb; y++) {
    const int32_t dyA = ((int32_t)y - cy) * 256 + 64;    /* sub-row A centre */
    const int32_t dyB = dyA + 128;                       /* sub-row B centre */
    const int32_t remA = r2q - dyA * dyA;
    const int32_t remB = r2q - dyB * dyB;

    if (remA <= 0 || remB <= 0) {
      const int32_t rem = remA > remB ? remA : remB;
      if (rem <= 0) continue;
      const int32_t xq = (int32_t)isqrt32((uint32_t)rem);
      aaSpan(cc - xq, cc + xq, y, c, 128);               /* only one sub-row */
      continue;
    }

    const int32_t xa = (int32_t)isqrt32((uint32_t)remA);
    const int32_t xb = (int32_t)isqrt32((uint32_t)remB);
    const int32_t xl = xa < xb ? xa : xb;                /* solid core  */
    const int32_t xh = xa < xb ? xb : xa;                /* fade band   */

    if (xl > 0) aaSpan(cc - xl, cc + xl, y, c, 256);
    else        blend(cx, y, c, 15);
    aaSpan(cc - xh, cc - xl, y, c, 128);
    aaSpan(cc + xl, cc + xh, y, c, 128);
  }
}

/* Ring of radius r and thickness t: one sample per row at the row centre.
   The band is only about a dot wide, so the horizontal coverage carries the
   smoothing; a second vertical pass would just dim the stroke. */
void Canvas::aaRing(int16_t cx, int16_t cy, int16_t r, int16_t t, Gray4 c)
{
  if (t <= 0) return;
  const int16_t ro = (int16_t)(r + (t + 1) / 2);   /* outer radius */
  const int16_t ri = (int16_t)(r - t / 2);         /* inner radius */
  if (ro <= 0) return;
  if (!bandRows((int16_t)(cy - ro), (int16_t)(cy + ro))) return;

  const int32_t ro2q = ((int32_t)ro * ro) << 16;
  const int32_t ri2q = ((int32_t)ri * ri) << 16;
  const int32_t cc   = ((int32_t)cx << 8) + 128;

  int16_t ya = (int16_t)(cy - ro), yb = (int16_t)(cy + ro);
  if (ya < _top) ya = _top;
  if (yb > (int16_t)(_top + _height - 1)) yb = (int16_t)(_top + _height - 1);

  for (int16_t y = ya; y <= yb; y++) {
    const int32_t dy = ((int32_t)y - cy) * 256 + 128;   /* row centre */
    const int32_t remo = ro2q - dy * dy;
    if (remo <= 0) continue;
    const int32_t xo = (int32_t)isqrt32((uint32_t)remo);

    int32_t xi = 0;
    if (ri > 0) {
      const int32_t remi = ri2q - dy * dy;
      if (remi > 0) xi = (int32_t)isqrt32((uint32_t)remi);
    }
    aaSpan(cc - xo, cc - xi, y, c, 256);
    aaSpan(cc + xi, cc + xo, y, c, 256);
  }
}