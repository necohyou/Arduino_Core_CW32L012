# Arduino Core for CW32L012 (WHXY)

Arduino core for the **CW32L012x8** — a Cortex-M0+ microcontroller with
64 KB flash, 8 KB SRAM and a 96 MHz RC clock. The core is register-level:
it talks to the chip through `cw32l012.h`, uses the Arm Toolchain for Embedded
(Clang/LLD/picolibc), and keeps the WHXY Standard Peripheral Library available
behind an optional build switch.

**Windows 10/11 x64 is the only supported host.** Linux and macOS are not
supported by this release.

## Highlights

- Pure-register Arduino core; no SPL driver code is compiled by default.
- **SPL Drivers** menu: opt in when a sketch needs the vendor `cw32l012_*.h`
  API. Default is `Disabled`, so normal builds stay small and fast.
- Any-pin UART, SPI and I²C routing through `PinMux` (SWD pins PA13/PA14
  excepted).
- 23 bundled libraries and 47 examples, including Wire, SPI, SPI slave, DAC,
  RTC, DMA, EEPROM, SD/FAT16, watchdog, op-amps, comparators, a 4-bit grey
  OLED driver with its anti-aliased drawing layer, and more.
- Arm Clang with LTO, picolibc, CMSIS-Core 6.4.0, SEGGER RTT backend.
- OpenOCD upload with CMSIS-DAP or J-Link; flash verify is part of the flow.
- 0.0.2 adds the 4-bit grey OLED stack (`SSD1327` + `EGFX`), transmit-only
  SPI bursts with DMA, fast pin I/O, flash prefetch at high clock, and a fix
  that lets flashed `.bin` images run their global constructors. 0.0.3 cleans
  up the overclock reference menu (`TRIM` / `RTC` / `HSE`) and fixes the RTC
  unlock, clock gating and start-up bugs that made `ref=rtc` hang. 0.0.1 was
  the first public release; see [`CHANGELOG.md`](CHANGELOG.md).

## Requirements

| Item | Version |
|---|---|
| Host | Windows 10/11 x64 |
| Arduino IDE | 2.x (Board Manager) or Arduino CLI 1.6+ |
| Toolchain | Arm Toolchain for Embedded 23.1.0 (downloaded automatically) |
| Upload tool | xPack OpenOCD 0.12.0-7 (downloaded automatically) |
| Probe | CMSIS-DAP/DAPLink or J-Link |

The toolchain archive is about 700 MB. The first Board Manager install
downloads it once; later builds reuse it.

## Installation

### Board Manager

1. Add this URL to **File → Preferences → Additional Boards Manager URLs**:

   ```text
   https://raw.githubusercontent.com/necohyou/Arduino_Core_CW32L012/main/package_whxy_index.json
   ```

2. Open **Tools → Board → Boards Manager**, search for **WHXY CW32L012**,
   and install version **0.0.2**.
3. Select **Tools → Board → WHXY CW32L012 → CW32L012 Generic Board
   (CW32L012x8)**. The FQBN is `WHXY:CW32L012:generic`.

The index is Windows-only and points at the archive in `dist/` plus the four
upstream tool releases listed in `package/tools.txt`.

### Arduino CLI

```powershell
arduino-cli core update-index --additional-urls https://raw.githubusercontent.com/necohyou/Arduino_Core_CW32L012/main/package_whxy_index.json
arduino-cli core install WHXY:CW32L012 --additional-urls https://raw.githubusercontent.com/necohyou/Arduino_Core_CW32L012/main/package_whxy_index.json
arduino-cli board details -b WHXY:CW32L012:generic
```

## Board defaults

The menu defaults are chosen so that a new sketch builds and serial output
works without extra configuration:

| Option | Default |
|---|---|
| HSI Frequency | 24 MHz |
| Frequency Reference | stored TRIM, no calibration |
| RTC Clock Source | LSI |
| analogWrite Output | PWM, ~10 kHz |
| UART3 / `Serial` | enabled, PF06 RX / PF07 TX |
| UART1 / UART2 | disabled |
| Serial Backend | on-chip UART |
| I2C1 / I2C2 | disabled |
| SPI1 / SPI2 / SPI3 | disabled |
| Optimization | `-Oz` |
| Link Time Optimization | enabled |
| SPL Drivers | **disabled** |
| printf / scanf | printf only, integer conversions |
| SWD Clock | 10 MHz |

The safe HSI frequencies are 1.5, 3, 6, 8, 12, 16, 24, 32, 48 and 96 MHz.
64, 72, 128, 144 and 147 MHz are marked **super unsafe**: they use an RC
TRIM closed loop against the selected reference and are outside the vendor
specification. The CW32L012 has no PLL. `Frequency Reference` picks that
reference: `TRIM` keeps the pre-stored trim code (no measurement), `RTC`
closes the loop against the RTC half-second window (LSE or LSI, whichever
`RTC Clock Source` selects; an LSE that fails to start falls back to LSI),
and `HSE` measures the 32 MHz crystal first and then trims the RC against it.

`SPL Drivers = Enabled` compiles the 28 SPL drivers into `libspl.a` and
exports `CW_SPL_ENABLED=1`; `Disabled` leaves them out and exports `0`.
LLD pulls only referenced archive members, so enabling the switch does not
add unused code to the image. The system file `system_cw32l012.c` is always
compiled because the core needs `SystemInit` and `SystemCoreClock`.

## Pin map

Pin names follow the chip: `PA0`…`PA15`, `PB0`…`PB15`, `PC13`…`PC15`,
`PF0/PF1/PF3/PF6/PF7`; zero-padded aliases such as `PB00` also work.

| Arduino | Chip pin | Function |
|---|---|---|
| A0–A7 | PA0–PA7 | ADC1_IN0…IN7 |
| A8 | PB0 | ADC1_IN8 |
| A9 | PB1 | ADC1_IN9 |
| A10 | PB10 | ADC1_IN10 |
| A11 | PB2 | ADC1_IN11 |
| LED_BUILTIN | PC13 | on-board LED |
| Serial RX/TX | PF06/PF07 | UART3 default pads |
| LSE | PC14/PC15 | 32.768 kHz crystal |
| DAC | PB00/PB01 | 12-bit DAC outputs |

Hardware PWM: PA10 (LPTIM), PB00 (HALLTIM), PB03 (GTIM3_CH2). Hardware
`pulseIn` capture: PA10 (ATIM_CH3), PB00 (GTIM1_CH3), PB03 (GTIM2_CH2).
Other pins fall back to software PWM / `pulseInLong()`.

## Libraries

| Group | Libraries |
|---|---|
| Core / math | `CW32L012_Basics`, `Math` (CORDIC, CRC accelerators) |
| Buses | `Wire`, `SPI`, `SPISlave` |
| Analog | `DAC`, `OPA`, `VC`, `LVD`, `Temperature` |
| Timing / system | `RTC`, `Watchdog`, `WWDT`, `LowPower`, `HSE` |
| Memory / storage | `EEPROM`, `SD` (SPI1 + FAT16), `DMA` |
| Signal | `IRMOD` |
| Display | `SSD1327` (128×128 4 bpp OLED, banded + DMA), `EGFX` (anti-aliased 16-level drawing) |

Every bundled library has at least one example. The platform ships 47
examples under `libraries/*/examples`.

## Command-line build and flash

```powershell
arduino-cli compile --fqbn WHXY:CW32L012:generic path\to\Blink
arduino-cli upload  -p COM13 --fqbn WHXY:CW32L012:generic --build-path path\to\build
```

`-p` is accepted by Arduino CLI but the upload recipe itself talks to the
probe through OpenOCD; the probe must be connected. The default recipe pins
the CMSIS-DAP **HID** backend for the onboard DAPLink (a v1 HID-only device);
OpenOCD's automatic backend selection can otherwise pick USB bulk and fail
with `CMD_INFO`. For an external CMSIS-DAP v2 probe, use **Upload Using
Programmer → DAPLink (CMSIS-DAP)**; for a J-Link, use **Segger J-Link**. The
`openocd_cw32.cfg` script erases the required pages, programs the image and
runs a verify pass.

Which probe the plain **Upload** button uses is decided at run time: the
recipe tries the on-board DAPLink first and, when OpenOCD reports that no
CMSIS-DAP device exists, replays the identical command against the J-Link
interface. That first pass is silent — a board with only a J-Link prints one
`Upload: no CMSIS-DAP probe found` line and then the run that worked, so a
successful upload never shows an OpenOCD error block. A board wired to either
probe uploads without touching the Tools menu. To pin one explicitly, use
**Upload Using Programmer** with `cmsis-dap` or `jlink` from `programmers.txt`:

```powershell
arduino-cli upload -p COM13 --fqbn WHXY:CW32L012:generic --build-path path\to\build
```

## Repository layout

```text
boards.txt, platform.txt, programmers.txt
cores/arduino/            Arduino API, core implementation, startup
mcu/inc/                  CW32L012 register headers (CMSIS-Core)
mcu/src/                  SPL sources and system_cw32l012.c
mcu/target/               linker script, FLM, OpenOCD config
variants/Generic/         pins_arduino.h
libraries/                23 libraries and 47 examples
dist/                     Board Manager platform archive
package/                  tools list and packaging notes
package_whxy_index.json   Board Manager index (Windows-only)
docs/VERIFICATION.md      test matrix for release 0.0.1
```

## Verification

Release 0.0.2 was tested on Windows 11 x64 with Arduino CLI 1.6.0 and ATfE
23.1.0:

- 47/47 examples compile with all SPI/I²C instances enabled.
- 47/47 examples compile again with all buses enabled **and** `SPL Drivers`
  enabled.
- Default build: 39/47 examples compile; the eight failures are bus examples
  (five SPI/I²C plus the three SSD1327 sketches) whose bus menu is off.
- Blink: 1224 bytes flash / 20 bytes RAM in both SPL modes.
- `SPL Drivers` off: 29 no-op prebuild hooks, zero SPL sources compiled,
  no `libspl.a` in the link line. On: 28 drivers compiled and linked.
- A sketch calling `GPIO_Init`/`GPIO_TogglePin` builds at 1180 bytes / 20 bytes
  with SPL enabled, and fails with an undefined-symbol error when disabled,
  as intended.
- Package test: isolated `core install` from the index succeeded, `board
  details` reported 0.0.2, and the installed core compiles Blink.
- `ssd1327_show` uploaded with J-Link and ran on the panel at 30–34 fps.

The detailed matrix is in [`docs/VERIFICATION.md`](docs/VERIFICATION.md).

## Licence

Original code in this repository is released under the **MIT licence**
(`LICENSE`). Bundled third-party components keep their own licences:

- `cores/arduino/api/` — ArduinoCore-API 1.5.2, LGPL-2.1-or-later.
- `mcu/inc/`, `mcu/src/` — WHXY CW32L012 SPL V1.0.5, WHXY code licence.
- Toolchain/openocd/CMSIS/RTT are downloaded separately and are not covered
  by the MIT licence.

See [`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md) and `LICENSES/` for
the full notices.

## Links

- WHXY: https://www.whxy.com/
- ATfE 23.1.0: https://github.com/arm/arm-toolchain/releases/tag/release-23.1.0-ATfE
- xPack OpenOCD: https://github.com/xpack-dev-tools/openocd-xpack/releases/tag/v0.12.0-7
- CMSIS 6: https://github.com/ARM-software/CMSIS_6/releases/tag/v6.4.0
- SEGGER RTT: https://github.com/SEGGERMicro/RTT/releases/tag/V8.58.0
