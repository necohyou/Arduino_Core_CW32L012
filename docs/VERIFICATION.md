# Verification — release 0.0.1

Date: 2026-12-10  
Host: Windows 11 Pro 10.0.26300 x64  
CLI: Arduino CLI 1.6.0  
Toolchain: Arm Toolchain for Embedded 23.1.0  
Probe: onboard DAPLink (CMSIS-DAP v1, HID); J-Link CDC UART also enumerated as COM13

## Compile matrix

The platform exposes 44 `.ino` examples under `libraries/*/examples`.
Every compile used a clean build directory.

| Configuration | Result | Notes |
|---|---|---|
| Default menus | **39 / 44 pass** | The five failures are bus examples with their bus menu off: `spi_transfer`, `spi_slave_echo`, `i2c_scanner`, `master_writer`, `slave_callbacks`. This is expected: the objects do not exist until the menu is enabled. |
| All SPI/I²C instances enabled (`spi1..3=on, i2c1..2=on`) | **44 / 44 pass** | `spi_slave_echo` uses `SPISlave3`, so `spi3=on` is required. |
| All SPI/I²C enabled + `SPL Drivers=Enabled` | **44 / 44 pass** | 28 SPL sources compiled into `libspl.a` for each clean build; image size unchanged where SPL is unreferenced. |

The default-menu five were recompiled with their required buses and passed:

| Example | Required menu | Result | Size |
|---|---|---|---|
| `spi_transfer` | `spi1=on` | PASS | 3480 B |
| `spi_slave_echo` | `spi3=on` | PASS | 4232 B (all-bus build) |
| `i2c_scanner` | `i2c1=on` | PASS | 4644 B |
| `master_writer` | `i2c1=on` | PASS | 5224 B |
| `slave_callbacks` | `i2c1=on` | PASS | 4016 B |

## SPL switch

| Check | Disabled (default) | Enabled |
|---|---|---|
| Prebuild hooks | 29 no-op (`cmd /c exit 0`) | 0 no-op |
| `spl_cw32l012_*.c` compiled | 0 | 28 |
| `system_cw32l012.c` | compiled | compiled |
| `libspl.a` in link line | no | yes |
| `CW_SPL_ENABLED` | 0 | 1 |
| Blink | 1196 B / 20 B | 1196 B / 20 B |
| `GPIO_Init` sketch | fails: `undefined symbol: GPIO_Init` | 1180 B / 20 B |

Incremental compile with no source changes on the test machine:

- SPL disabled: **4.22 s**
- SPL enabled: **8.46 s**
- Difference: about **4.2 s**, from the 28 extra Clang invocations.

## Package install

The Windows-only index and `dist/WHXY-CW32L012-0.0.1.zip` were tested in an
isolated Arduino CLI data directory (not the user's normal Arduino data):

1. Served the index and archive over a local HTTP copy.
2. `arduino-cli core update-index --additional-urls <local index>`.
3. `arduino-cli core install WHXY:CW32L012`.
4. `arduino-cli board details -b WHXY:CW32L012:generic` → **Board version 0.0.1**.
5. `SPL Drivers` appears between **LTO** and **printf / scanf**; default is
   `Disabled (register core, default)`.
6. Clean Blink compile: 1196 B / 20 B.
7. Clean SPL-on compile: 28 drivers compiled, `libspl.a` linked.

## Upload

Blink was uploaded to the connected CW32L012 board through OpenOCD's default
Upload recipe (onboard DAPLink, CMSIS-DAP v1 HID):

```text
CW32 flash: erased 3 pages
CW32 flash: programmed 299 words
CW32 flash: verify OK
```

A final re-test initially failed with `CMSIS-DAP command CMD_INFO failed`:
OpenOCD's automatic backend selected USB bulk on this HID-only DAPLink.
`platform.txt` now pins `cmsis-dap backend hid` for the default Upload path;
The same upload then completed with the log above, exit code 0. No
peripheral-level board regression was repeated for this release; the compile
matrix above is the release gate.

## Caveats

- Only the Windows x64 host is supported and tested.
- The experimental 64/72/128/144/147 MHz menu entries are outside the vendor
  specification and are not part of the release gate.
- The 44-example matrix covers compilation; board-level behaviour of every
  peripheral was validated during development, not re-run for 0.0.1.
