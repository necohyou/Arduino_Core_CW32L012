# UART / SPI / I2C 30-minute frequency sweep

This directory contains the release-test stress harness for the CW32L012
core.  It is intentionally kept outside `libraries/` and the Board Manager
archive: it needs loopback wiring and runs for hours.

## Wiring

Use four jumper wires (plus a common ground if the boards are separate):

| Bus | CW32L012 pins | Connection |
|---|---|---|
| UART1 | PA02 (TX), PA03 (RX) | PA02 ↔ PA03 |
| SPI1 | PA07 (MOSI), PA06 (MISO), PA05 (SCK) | PA07 ↔ PA06; SCK is output-only |
| I2C1 ↔ I2C2 | PB06/PB07 (Wire) and PB10/PB11 (Wire1) | PB06 ↔ PB10 (SCL), PB07 ↔ PB11 (SDA) |

`PA04` is used as a software SPI chip-select and does not need a wire.

The DAPLink VCP is UART3 (`Serial`, PF06/PF07) at **9600 8N1** and is the
control/log port.  The harness never uses it as a stress path.

The I2C library enables the CW32 internal pull-ups.  If the jumpers are
long or the bus is noisy, add external 4.7 kΩ pull-ups to 3.3 V on SCL/SDA.

## Files

- `bus_stress/bus_stress.ino` — one firmware image per frequency; runs
  UART1, SPI1, I2C1 (master) and I2C2 (slave at 0x42) in every round.
- `wire_check/wire_check.ino` — verifies the four loopback paths before a
  long run.  It reports `WIRE_CHECK_RESULT PASS` only when both the high and
  low phases follow.
- `run_bus_stress.ps1` — reads the clock menu from `boards.txt`, compiles
  and uploads each frequency in menu order, runs it for 30 minutes by
  default, captures COM7, and writes `summary.csv` plus one log per
  frequency.

## Run

From the repository root:

```powershell
pwsh -File tests\stress\run_bus_stress.ps1
```

Useful smoke-test options:

```powershell
# only 24 MHz, 60 seconds, no wiring check
pwsh -File tests\stress\run_bus_stress.ps1 -Only 24m -Minutes 1 -SkipWiringCheck

# compile/upload one frequency for 30 minutes
pwsh -File tests\stress\run_bus_stress.ps1 -Only 24m
```

The default is **15 menu frequencies × 30 minutes = 7.5 hours**.  The menu
order is taken from `boards.txt`; do not reorder the frequency table in the
script.

The script requires:

- Arduino CLI 1.6+ at the default Arduino IDE path (override with
  `-ArduinoCli`);
- the local core installed at
  `packages/WHXY/hardware/CW32L012/0.0.1` (the repository root);
- the DAPLink VCP on `COM7` (override with `-SerialPort`);
- the upload probe on `COM13` (override with `-UploadPort`).

`wire_check` is run first unless `-SkipWiringCheck` is given.  A failed
wiring check stops the sweep before any 30-minute run.

## What each run does

The firmware keeps all three buses active in the same loop:

- UART1: 32-byte pattern write, immediate loopback read and compare.
- SPI1: 32-byte full-duplex transfer with MOSI→MISO loopback and compare.
- I2C: 32-byte write to the I2C2 slave, 32-byte read back with an XOR
  transform and compare.

A run is `PASS` only when every bus moved bytes and no bus reported an
error.  `STRESS_DONE` includes per-bus byte counts, error counts and the
first error code.  A missing `STRESS_DONE` is reported as `TIMEOUT`.

The test intentionally leaves 64/72/128/144/147 MHz in the sweep.  Those
are the "super unsafe" menu entries; a hang or reset there is a valid
result, not a reason to remove the entry from the report.
