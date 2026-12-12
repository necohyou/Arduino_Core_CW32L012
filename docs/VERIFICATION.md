# Verification — release 0.0.3

## Release 0.0.3 — overclock reference menu

Date: 2026-12-13
Host: Windows 11 Pro 10.0.26300 x64
Probe: J-Link OB-RA4M2 (SWD 4 MHz), probe firmware 0.0.3 build

### Menu

`Frequency Reference (overclock)` now offers `TRIM` (default), `RTC` and
`HSE`. `RTC` takes its reference from the `RTC Clock Source` menu, which has
exactly two entries: `LSE` and `LSI`.

### Compile matrix

5 clock bands (64 / 72 / 128 / 144 / 147 MHz) × 5 combinations (trim-lse,
rtc-lsi, rtc-lse, hse-lsi, hse-lse) = **25 / 25 compiled**, using a clean
build directory for each.

### Bench measurements (J-Link, probe sketch reading the calibrator output)

| Clock | Reference | Locked TRIM | Residual |
|---|---|---|---|
| 147 MHz | rtc = lse | 0x7FF | −0.010 % |
| 147 MHz | rtc = lsi | 0x7FF | −0.352 % (LSI's own error) |
| 147 MHz | hse | 0x7FF | −0.021 % |
| 144 MHz | rtc = lse / hse | 0x7FA | −0.137 % / −0.152 % |
| 128 MHz | rtc = lse / hse | 0x7DE | +0.010 % / −0.018 % |
| 64 MHz | rtc = lsi / hse | 0x6D6 / 0x6D4 | +0.033 % / +0.019 % |

`CR1` read back `0x200` with `rtc=lsi` and `0` with `rtc=lse`, and the
calendar `TIME` register advanced across samples — the source change and the
0.5 s window are real, not just bookkeeping.

Note for future debugging: halting the core under the debugger also stops the
RTC counter on this part, so `TIME` must be sampled while the core runs.

# Verification — release 0.0.2

Date: 2026-12-12
Host: Windows 11 Pro 10.0.26300 x64
CLI: Arduino CLI 1.6.0
Toolchain: Arm Toolchain for Embedded 23.1.0
Probe: onboard DAPLink (CMSIS-DAP v1, HID); J-Link CDC UART also enumerated as COM13

## What this release adds

- `libraries/SSD1327`: 128×128 4 bpp driver that renders into two 2 KiB band
  buffers ping-ponged over DMA, with per-band windows and dirty-band updates.
- `libraries/EGFX`: anti-aliased 16-level drawing on a band-clipped canvas.
- Transmit-only `SPI::write()` / `SPI::writeDma()` with `dmaBusy()` / `dmaWait()`.
- `portOutputRegister()` / `portInputRegister()` in `pins_arduino.h`.
- `FLASH_CR2` latency, prefetch and cache programmed together with the clock.
- `.init_array` / `.preinit_array` kept in the `.bin` and `.hex` images.

## Compile matrix

The platform exposes 47 `.ino` examples under `libraries/*/examples`. Every
compile used a clean build directory.

| Configuration | Result | Notes |
|---|---|---|
| Default menus | **39 / 47 pass** | The eight failures all need a bus menu: `spi_transfer`, `spi_slave_echo`, `i2c_scanner`, `master_writer`, `slave_callbacks` and `ssd1327_show` / `ssd1327_animation` / `ssd1327_testcard` (SPI1). The objects they talk to do not exist until the menu is enabled. |
| All SPI/I²C instances enabled (`spi1..3=on, i2c1..2=on`) | **47 / 47 pass** | `spi_slave_echo` uses `SPISlave3`, so `spi3=on` is required; the display examples need `spi1=on`. |
| All SPI/I²C enabled + `SPL Drivers=Enabled` | **47 / 47 pass** | 28 SPL sources compiled into `libspl.a` for each clean build; image size unchanged where SPL is unreferenced. |

The eight default-menu failures were recompiled with their required buses and
all passed:

| Example | Required menu | Result | Size |
|---|---|---|---|
| `spi_transfer` | `spi1=on` | PASS | 3500 B |
| `spi_slave_echo` | `spi3=on` | PASS | 4252 B (all-bus build) |
| `i2c_scanner` | `i2c1=on` | PASS | 4664 B |
| `master_writer` | `i2c1=on` | PASS | 5244 B |
| `slave_callbacks` | `i2c1=on` | PASS | 4032 B |
| `ssd1327_show` | `spi1=on` | PASS | 22232 B |
| `ssd1327_animation` | `spi1=on` | PASS | 11528 B |
| `ssd1327_testcard` | `spi1=on` | PASS | 9856 B |

Sizes of the three sketches this release adds (all-bus build):

| Example | Flash | RAM |
|---|---|---|
| `ssd1327_show` | 22 232 B (34%) | 4 764 B (58%) |
| `ssd1327_animation` | 11 528 B (18%) | 4 280 B (52%) |
| `ssd1327_testcard` | 9 856 B (15%) | 4 264 B (52%) |

## SPL switch

| Check | Disabled (default) | Enabled |
|---|---|---|
| Prebuild hooks | 29 no-op (`cmd /c exit 0`) | 0 no-op |
| `spl_cw32l012_*.c` compiled | 0 | 28 |
| `system_cw32l012.c` | compiled | compiled |
| `libspl.a` in link line | no | yes |
| `CW_SPL_ENABLED` | 0 | 1 |
| Blink | 1224 B / 20 B | 1224 B / 20 B |
| `GPIO_Init` sketch | fails: `undefined symbol: GPIO_Init` | 1180 B / 20 B |

## On-board

`ssd1327_show` was run on a CW32L012 with the 147 MHz clock menu and SPI1 at
18.375 MHz, driving a Futaba ELW1501AAR 128×128 16-level panel. The panel is
scanned at about 120 Hz (`0xB3 = 0x10`) and receives a full 8 KiB frame per
update. Telemetry read off the panel during the run: **33.9 fps**, 24.13 ℃,
146.5088 MHz CPU (measured against the LSI), 18.3136 MHz SPI, 3.263 V.
With the full scene — five nebulae, twelve primitives and the star stream —
the frame rate stays between 30 and 34 fps.

The driver was also exercised on an RP2040 (Arduino-Pico core, SPI at 24 MHz,
no DMA path) as a cross-check that the timing is not CW32-specific; the Rust
`embassy` port of the same animation is what `ssd1327_animation` is translated
from.

## Package install

The Windows-only index and `dist/WHXY-CW32L012-0.0.2.zip` were tested in an
isolated Arduino CLI data directory (not the user's normal Arduino data), with
the tool tree shared by a directory junction so the 700 MB toolchain download
was not repeated:

1. Served the index and archive over a local HTTP copy.
2. `arduino-cli core update-index --additional-urls <local index>`.
3. `arduino-cli core install WHXY:CW32L012 --additional-urls <local index>` →
   `Platform WHXY:CW32L012@0.0.2 installed`; the archive extracted to
   `packages/WHXY/hardware/CW32L012/0.0.2` with 23 libraries and 47 examples.
4. `arduino-cli board details -b WHXY:CW32L012:generic` → **Board version 0.0.2**.
5. `SPL Drivers` appears between **LTO** and **printf / scanf**; default is
   `Disabled (register core, default)`.
6. Clean Blink compile from the installed core: 1224 B / 20 B, in both SPL
   modes; `libspl.a` is on the link line when SPL is enabled.
7. `ssd1327_show` compiled from the installed core at
   `opt=o2,clock=147m,spi1=on`: 37 304 B / 4 784 B — same numbers as the
   working tree.

One packaging trap worth recording: `[IO.Compression.ZipFile]::CreateFromDirectory`
on Windows PowerShell stores entries with backslashes and without the root
folder, and the resulting archive installs nowhere. `package/make_release.ps1`
writes the entries by hand (forward slashes, `CW32L012/` root) for that reason.

## Caveats

- Only the Windows x64 host is supported and tested.
- The experimental 64/72/128/144/147 MHz menu entries are outside the vendor
  specification and are not part of the release gate.
- The 47-example matrix covers compilation; board-level behaviour of every
  peripheral was validated during development, not re-run for 0.0.2. The
  display stack is the exception: it was exercised on the panel for this
  release.
