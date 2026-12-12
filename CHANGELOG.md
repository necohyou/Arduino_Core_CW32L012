# Changelog

## 0.0.2 — 2026-12-12

### Added

- `SSD1327`: 128×128 4 bpp OLED driver. A frame is rendered into two 2 KiB
  band buffers (4 bands of 32 rows) that ping-pong over DMA, with per-band
  address windows and dirty-band updates, so a full 8 KiB frame fits in the
  8 KiB of RAM. Three examples: `ssd1327_show`, `ssd1327_animation`,
  `ssd1327_testcard`.
- `EGFX`: anti-aliased 16-level drawing — lines, polygons, circles, ellipses,
  arcs, gradient fills — on a canvas clipped to the band being rendered.
- `SPI`: transmit-only `write()` and `writeDma()` for write-only devices, with
  `dmaBusy()` / `dmaWait()` so the caller knows when the buffer is free.
- `pins_arduino.h`: `portOutputRegister()` / `portInputRegister()` for the
  fast pin I/O that libraries such as Adafruit_BusIO use.
- `cores`: header-only `Print.h`, `Printable.h`, `Stream.h` shims.

### Fixed

- `platform.txt`: keep `.init_array` / `.preinit_array` in the `.bin` and
  `.hex` images. Sketches with global objects hard-faulted in
  `__libc_init_array` when flashed from an image built without them.
- `ClockManager`: program the `FLASH_CR2` latency, prefetch and cache bits
  together with the clock. At 147 MHz a 4 bpp 128×128 frame went from 22.7 ms
  to 19.6 ms.

### Changed

- 23 bundled libraries and 47 examples (22 / 44 in 0.0.1).

## 0.0.1 — 2026-12-10

- First public release: register-level core with the SPL switch, 22 libraries,
  44 examples, Windows x64 Board Manager package.
