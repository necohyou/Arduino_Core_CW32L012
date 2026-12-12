# Concurrent UART / SPI / I2C 30-minute frequency sweep

This directory contains the release-test stress harness for the CW32L012
core.  It is intentionally kept outside `libraries/` and the Board Manager
archive: it needs a second MCU (or loopback wiring) and runs for hours.

## Two benches

`bus_stress.ino` builds for two different benches.  Pick one with the
`PEER_SELF` macro at the top of the sketch.

| `PEER_SELF` | Bench | Peer for SPI / I2C |
|---|---|---|
| `0` (default) | RP2040 as the CW32's helper peripheral | Rust firmware in `rp2040_peer/` |
| `1` | Pure jumper loopback, one board | SPI mirrors MOSI→MISO, `Wire1` is the I2C slave |

### RP2040 bench (`PEER_SELF 0`)

The RP2040 is wired pin-to-pin to the CW32L012 and plays both peers at
once, so UART, SPI and I2C all have a real counterpart:

| Bus | CW32L012 | RP2040 | Peer implementation |
|---|---|---|---|
| UART1 | PA02 (TX), PA03 (RX) | — | PA02 ↔ PA03 jumper on the CW32 side |
| SPI1 | PA05 SCK, PA07 MOSI, PA06 MISO | GP05, GP07, GP06 | PIO0 SM0 combinational mirror: MOSI in → MISO out, ~24 ns latency |
| I2C1 | PB06 SCL, PB07 SDA | GP20, GP21 | SIO open-drain bit-banged target, address `0x42` |

`PA04` is a software SPI chip-select and needs no wire.  There are no
external I2C pull-ups on this bench, so both ends enable their internal
pull-ups and the bus runs at **100 kHz**.

Because the target is bit-banged, the I2C transaction length is **fixed at
64 bytes in each direction**; the payload length is compiled into both
sides (`kI2cPayload` in the sketch, `XFER_LEN` in the peer).  Change one and
you must reflash the other.

### Jumper bench (`PEER_SELF 1`)

| Bus | CW32L012 pins | Connection |
|---|---|---|
| UART1 | PA02 (TX), PA03 (RX) | PA02 ↔ PA03 |
| SPI1 | PA07 (MOSI), PA06 (MISO), PA05 (SCK) | PA07 ↔ PA06; SCK is output-only |
| I2C1 ↔ I2C2 | PB06/PB07 (Wire) and PB10/PB11 (Wire1) | PB06 ↔ PB10 (SCL), PB07 ↔ PB11 (SDA) |

## Payloads

| Bus | Bytes per round | Engine |
|---|---|---|
| UART1 | 128 | RX DMA + TX DMA (CH1/CH2) at 115200…460800 baud |
| SPI1 | 1024 | RX DMA + TX DMA (CH3/CH4) at `min(F_CPU/4, 4 MHz)` |
| I2C1 | 64 write + 64 read | LPI2C master clocked by the CPU at 100 kHz |

SPI is capped at 4 MHz: the PIO mirror itself would allow 6 MHz, but at 6 MHz
the I2C leg starts losing transactions on this wiring (no external pull-ups,
long jumpers).  4 MHz keeps a 1024-byte frame on the wire for 2 ms of the
13 ms round.  The I2C transaction (128 bytes at 100 kHz) is the slowest link
and therefore paces the round; UART and SPI are sized so their DMA transfers
are still in flight while the CPU clocks I2C.

## Concurrency, not phase switching

There is no "UART for 10 minutes, then SPI, then I2C" mode.  In every
round the firmware:

1. arms UART1 RX DMA and TX DMA;
2. arms SPI1 RX DMA and TX DMA;
3. starts the I2C1 write/read transaction on the CPU.

The UART and SPI DMA engines keep moving bytes while the CPU is clocking
I2C.  The `concurrent=` counter in `STAT` / `STRESS_DONE` is incremented
only when the UART and SPI DMA counters both went down while the I2C
transaction was in progress.  A run is `PASS` only if at least 99.5 % of the
rounds were concurrent (a handful can miss the check when a DMA transfer
finishes a few microseconds early; a sequential implementation scores 0), so a
result cannot silently fall back to phase switching.

## I2C error accounting

`i2c_err` counts hard failures (write NACK/timeout, short read, byte
mismatch).  `i2c_soft` counts transactions that failed once and went
through on the retry; a bit-banged target can lose a transaction when the
CW32 is reset in the middle of one.  Soft recoveries are reported but do
not fail the run — until they exceed `kI2cSoftLimit`, after which failures
are counted as hard errors.

## Files

- `bus_stress/bus_stress.ino` — one firmware image per frequency.
- `wire_check/wire_check.ino` — real-transfer continuity check (UART
  loopback, SPI mirror, 64-byte I2C write/read) before a long run.
- `rp2040_peer/` — Rust peer firmware for the RP2040 bench.
- `run_bus_stress.ps1` — reads the clock menu from `boards.txt`, compiles
  and uploads each frequency in menu order, runs it for 30 minutes by
  default, captures COM7, and writes `summary.csv` plus one log per
  frequency.

## Building and flashing the RP2040 peer

The peer is a `no_std` Rust binary for `thumbv6m-none-eabi`.  `cargo`
output is redirected out of the repository:

```powershell
$env:CARGO_TARGET_DIR = "$env:TEMP\cw32_peer_target"
cd tests\stress\rp2040_peer
cargo build --release --offline
probe-rs download --chip RP2040 --probe 1366:1024:000023121301 `
  "$env:TEMP\cw32_peer_target\thumbv6m-none-eabi\release\cw32-bus-peer"
probe-rs run --chip RP2040 --probe 1366:1024:000023121301 --non-interactive `
  "$env:TEMP\cw32_peer_target\thumbv6m-none-eabi\release\cw32-bus-peer"
```

Leave the `run` process alive for the whole sweep: it is the peer.  It
prints over RTT (`ChannelMode::NoBlockSkip`, so it never blocks when no
debugger is attached) and logs one line a minute:

```
PEER i2c start=… addr_ok=… addr_bad=… wr=… rd=… wr_b=… rd_b=… last_len=…
```

`probe-rs download` without `--verify`; verification fails on this target.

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
  `packages/WHXY/hardware/CW32L012/<version>` (the repository root);
- the DAPLink VCP on `COM7` (override with `-SerialPort`);
- the upload probe on `COM13` (override with `-UploadPort`);
- `-Programmer jlink` when the SWD side is a Segger probe instead of the
  on-board DAPLink; without it the script uses the board's default recipe.

`wire_check` is run first unless `-SkipWiringCheck` is given.  A failed
wiring check stops the sweep before any 30-minute run.

## What each run does

- UART1: 128-byte pattern written by TX DMA, received by RX DMA, compare.
- SPI1: 1024-byte full-duplex DMA transfer over MOSI→MISO, compare.
- I2C: 64-byte write to the target, 64-byte read back with an XOR
  transform and compare.

A run is `PASS` only when every bus moved bytes, no bus reported a hard
error, and every round recorded real UART+SPI DMA progress during the I2C
transaction.  `STRESS_DONE` includes per-bus byte counts, error counts,
`concurrent` rounds and the first error code.  A missing `STRESS_DONE` is
reported as `TIMEOUT`.

The test intentionally leaves 64/72/128/144/147 MHz in the sweep.  Those
are the "super unsafe" menu entries; a hang or reset there is a valid
result, not a reason to remove the entry from the report.
