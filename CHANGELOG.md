# Changelog

## 0.0.3 — 2026-12-13

### Changed

- `Frequency Reference (overclock)` menu is now three entries: `TRIM`
  (default, uses the pre-stored code, no measurement), `RTC` and `HSE`. The
  old `lse` / `lsi` entries are gone: with `RTC` selected, the reference is
  whatever `RTC Clock Source` picks (`LSE` or `LSI`, nothing else), and an
  LSE that fails to start falls back to LSI. `HSE` keeps using the 32 MHz
  crystal through the ratio measurement.

### Fixed

- `clock_cal`: the RTC was never actually unlocked. The code wrote `0xCA`
  and then `0x55`, but `0x55` is the lock word — the second unlock word is
  `0x53` — so every CR0/CR1/IER write was silently dropped and `ref=rtc`
  hung in `wait_edge()` waiting for an interval interrupt that could never
  come.
- `clock_cal`: the RTC peripheral clock (`APBEN2.RTC`) was not enabled
  during calibration, which drops register writes the same way. It is now
  enabled before the first access.
- `clock_cal`: the calendar was only programmed on a power-on reset, so a
  warm start (debugger reset, or a reset after the RTC had never run) left
  `CR0.START = 0`. The calendar is now programmed whenever it is not running
  or has no valid date.
- `wiring` / `RTC`: `CR1` (the RTC source mux) is write protected while the
  calendar runs; changing the source now stops the calendar, writes the
  source and restarts it. This also fixes `RTC.begin()` source changes on a
  warm start.

Verified on the bench board: 25 build combinations (5 clock bands × trim /
rtc-lsi / rtc-lse / hse-lsi / hse-lse) compile, and on hardware `rtc=lse`,
`rtc=lsi` and `hse` all lock and report `cw_trim_ref_used` correctly
(147 MHz: trim 0x7FF with -0.010 % / -0.352 % / -0.021 % residual; 64 MHz:
0x6D6 / 0x6D4 with +0.033 % / +0.019 %).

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
