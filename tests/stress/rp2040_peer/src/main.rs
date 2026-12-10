//! RP2040 peer for the CW32L012 UART/SPI/I2C super-stress test.
//!
//! The RP2040 replaces the jumper wires that a single-board loopback would
//! need.  It does *not* drive the transfer pacing — the CW32L012 is the unit
//! under test and always the bus master.  The RP2040 only plays the role of
//! copper:
//!
//! * **SPI1 mirror** — PIO0 SM0 copies GP07 (MOSI from CW32 PA07) onto GP06
//!   (MISO back to CW32 PA06) combinationally, ~3 PIO cycles of delay at
//!   125 MHz.  That is a true wire replacement, so the CW32 sees RX == TX
//!   byte for byte and any bit slip, drop or inversion shows up as a data
//!   error on the CW32 side.  Latency 24 ns limits the usable SCK to about
//!   8 MHz, which is what the sketch uses.
//! * **I2C target** — GP20 (SCL, from CW32 PB06) / GP21 (SDA, from CW32 PB07)
//!   bit-banged in open-drain through SIO, address `0x42`.  A write stores
//!   the payload; a read returns the stored bytes XOR `0xA5`.  No external
//!   pull-ups are fitted, so both ends enable their internal pull-ups.
//!
//! The I2C loop is the only thing on the CPU; the SPI mirror is a PIO state
//! machine, so both run at the same time by construction.
//!
//! Wiring (CW32L012 pad -> RP2040 GPIO):
//!
//!   PA05 SCK  -> GP05   (not used by the mirror, kept for scope probing)
//!   PA06 MISO <- GP06
//!   PA07 MOSI -> GP07
//!   PB06 SCL  -> GP20
//!   PB07 SDA  -> GP21
//!
//! Build:  cargo build --release
//! Flash:  probe-rs run --chip RP2040 --probe 1366:1024:... target/.../cw32-bus-peer

#![no_std]
#![no_main]

use panic_halt as _;
use pio::pio_asm;
use rp2040_hal as hal;
use rtt_target::rprintln;

use hal::gpio::FunctionPio0;
use hal::pio::{PIOBuilder, PIOExt, PinDir};

#[link_section = ".boot2"]
#[used]
pub static BOOT2: [u8; 256] = rp2040_boot2::BOOT_LOADER_GENERIC_03H;

/* SIO single-cycle IO registers, used for open-drain I2C. */
const SIO_IN: *const u32 = 0xD000_0004 as *const u32;
const SIO_OUT_CLR: *mut u32 = 0xD000_0018 as *mut u32;
const SIO_OE_SET: *mut u32 = 0xD000_0024 as *mut u32;
const SIO_OE_CLR: *mut u32 = 0xD000_0028 as *mut u32;

const SDA: u32 = 1 << 21;
const SCL: u32 = 1 << 20;
const I2C_ADDR: u8 = 0x42;
const XOR_KEY: u8 = 0xA5;
const MEM_LEN: usize = 256;
/// Bytes per I2C transaction, both directions.  Fixed length keeps the target
/// in sync with the master without needing a STOP detector.
const XFER_LEN: usize = 64;

/// Diagnostics only: how often a clock edge never arrived.
static mut SCL_TIMEOUTS: u32 = 0;

#[inline]
fn sda_low() {
    unsafe {
        core::ptr::write_volatile(SIO_OUT_CLR, SDA);
        core::ptr::write_volatile(SIO_OE_SET, SDA);
    }
}

#[inline]
fn sda_release() {
    unsafe { core::ptr::write_volatile(SIO_OE_CLR, SDA) }
}

#[inline]
fn sda_hi() -> bool {
    unsafe { core::ptr::read_volatile(SIO_IN) & SDA != 0 }
}

#[inline]
fn scl_hi() -> bool {
    unsafe { core::ptr::read_volatile(SIO_IN) & SCL != 0 }
}

fn wait_scl(high: bool, timer: &hal::Timer, us: u64) -> bool {
    let t0 = timer.get_counter().ticks();
    loop {
        if scl_hi() == high {
            return true;
        }
        if timer.get_counter().ticks() - t0 > us {
            unsafe { SCL_TIMEOUTS += 1; }
            return false;
        }
    }
}

/// Wait for a (repeated) START: bus must first be idle (SCL high && SDA high),
/// then SDA falls while SCL is still high.
///
/// (A loose "SCL high && SDA low" test was tried and made things worse: a data
/// bit inside a transaction looks exactly like that, so the target re-synced on
/// the wrong edge and mangled the following byte.  The real fix for the missed
/// transactions was the master honouring tBUF between a STOP and the next
/// START.)
fn wait_start(timer: &hal::Timer) -> bool {
    let t0 = timer.get_counter().ticks();
    loop {
        if scl_hi() && sda_hi() {
            break;
        }
        if timer.get_counter().ticks() - t0 > 50_000 {
            return false;
        }
    }
    let t1 = timer.get_counter().ticks();
    loop {
        if !sda_hi() {
            return scl_hi();
        }
        if timer.get_counter().ticks() - t1 > 200_000 {
            return false;
        }
    }
}

fn read_byte(timer: &hal::Timer) -> Option<u8> {
    let mut v = 0u8;
    for i in 0..8 {
        if !wait_scl(true, timer, 250) {
            return None;
        }
        if sda_hi() {
            v |= 1 << (7 - i);
        }
        if !wait_scl(false, timer, 250) {
            return None;
        }
    }
    Some(v)
}

/// Drive ACK: SDA low during the 9th clock.
fn send_ack(timer: &hal::Timer) -> bool {
    if !wait_scl(false, timer, 250) {
        return false;
    }
    sda_low();
    if !wait_scl(true, timer, 250) {
        return false;
    }
    if !wait_scl(false, timer, 250) {
        return false;
    }
    sda_release();
    true
}

/// Shift out one byte MSB first. Returns with SCL high after bit 7.
fn write_byte(b: u8, timer: &hal::Timer) -> bool {
    for i in 0..8 {
        if !wait_scl(false, timer, 250) {
            return false;
        }
        if b & (1 << (7 - i)) != 0 {
            sda_release();
        } else {
            sda_low();
        }
        if !wait_scl(true, timer, 250) {
            return false;
        }
    }
    true
}

/// Read the master ACK on the 9th clock. true == ACK (SDA low).
///
/// On a NACK the master is already heading for the STOP, so we must return at
/// once: waiting for one more SCL falling edge costs a full timeout and makes
/// the target miss the START of the next transaction.  At 24 MHz the gap
/// between transactions hid that, at 96 MHz it showed up as a few hundred
/// recovered transactions per minute.
fn read_ack(timer: &hal::Timer) -> bool {
    if !wait_scl(false, timer, 250) {
        return false;
    }
    sda_release();
    if !wait_scl(true, timer, 250) {
        return false;
    }
    let ack = !sda_hi();
    if !ack {
        return false;
    }
    if !wait_scl(false, timer, 250) {
        return false;
    }
    true
}

#[hal::entry]
fn main() -> ! {
    // NoBlockSkip: without a debugger attached the buffer overflows and drops
    // data instead of blocking the state machine.
    rtt_target::rtt_init_print!(rtt_target::ChannelMode::NoBlockSkip, 4096);
    rprintln!("CW32-BUS-PEER boot");

    let mut pac = hal::pac::Peripherals::take().unwrap();
    let mut watchdog = hal::Watchdog::new(pac.WATCHDOG);
    let clocks = hal::clocks::init_clocks_and_plls(
        12_000_000,
        pac.XOSC,
        pac.CLOCKS,
        pac.PLL_SYS,
        pac.PLL_USB,
        &mut pac.RESETS,
        &mut watchdog,
    )
    .ok()
    .unwrap();
    let timer = hal::Timer::new(pac.TIMER, &mut pac.RESETS, &clocks);

    let sio = hal::Sio::new(pac.SIO);
    let pins = hal::gpio::Pins::new(
        pac.IO_BANK0,
        pac.PADS_BANK0,
        sio.gpio_bank0,
        &mut pac.RESETS,
    );

    /* ---------------- SPI mirror: GP07 in, GP06 out ---------------- */
    let _mosi = pins.gpio7.into_function::<FunctionPio0>();
    let _miso = pins.gpio6.into_function::<FunctionPio0>();

    let mirror = pio_asm!(
        ".wrap_target",
        "start:",
        "jmp pin hi",
        "set pins, 0",
        "jmp start",
        "hi:",
        "set pins, 1",
        ".wrap"
    );

    let (mut pio0, sm0, _, _, _) = pac.PIO0.split(&mut pac.RESETS);
    let installed = pio0.install(&mirror.program).unwrap();
    let (mut sm, _rx, _tx) = PIOBuilder::from_installed_program(installed)
        .set_pins(6, 1)
        .jmp_pin(7)
        .clock_divisor_fixed_point(1, 0)
        .build(sm0);
    sm.set_pindirs([(6, PinDir::Output)]);
    let _sm = sm.start();

    /* ---------------- I2C target: GP20 SCL, GP21 SDA ---------------- */
    let _scl = pins.gpio20.into_pull_up_input();
    let _sda = pins.gpio21.into_pull_up_input();
    sda_release();

    rprintln!("CW32-BUS-PEER ready: spi mirror GP07->GP06, i2c target 0x42 GP20/GP21");

    let mut mem = [0u8; MEM_LEN];
    let mut wr_len = 0usize;
    let mut starts = 0u32;
    let mut addr_ok = 0u32;
    let mut addr_bad = 0u32;
    let mut writes = 0u32;
    let mut reads = 0u32;
    let mut wr_bytes = 0u64;
    let mut rd_bytes = 0u64;
    let mut misses = 0u32;
    let mut last = timer.get_counter().ticks();

    loop {
        // Never stay on the bus between transactions.  A master reset in the
        // middle of a byte used to leave SDA driven low here, and since
        // wait_start() requires an idle bus the target then dead-locked itself
        // for good (master saw a stuck bus -> timeout, no START ever again).
        sda_release();

        let now = timer.get_counter().ticks();
        if now.wrapping_sub(last) >= 60_000_000 {
            last = now;
            rprintln!(
                "PEER i2c start={} miss={} to={} addr_ok={} addr_bad={} wr={} rd={} wr_b={} rd_b={} last_len={}",
                starts,
                misses,
                unsafe { SCL_TIMEOUTS },
                addr_ok,
                addr_bad,
                writes,
                reads,
                wr_bytes,
                rd_bytes,
                wr_len
            );
        }

        if !wait_start(&timer) {
            misses += 1;
            continue;
        }
        starts += 1;

        // START leaves SCL high; the first clock edge comes when the master
        // pulls SCL low.  Reading before that would shift the address by one.
        if !wait_scl(false, &timer, 5_000) {
            continue;
        }
        let addr = match read_byte(&timer) {
            Some(v) => v,
            None => continue,
        };
        if (addr >> 1) != I2C_ADDR {
            addr_bad += 1;
            continue;
        }
        addr_ok += 1;
        let is_read = addr & 1 != 0;
        if !send_ack(&timer) {
            continue;
        }

        if is_read {
            reads += 1;
            let mut i = 0usize;
            // Fixed length: waiting for a STOP edge instead used to swallow the
            // first bits of the NEXT transaction as data and shift everything.
            while i < XFER_LEN {
                let b = mem[i % MEM_LEN] ^ XOR_KEY;
                if !write_byte(b, &timer) {
                    break;
                }
                let ack = read_ack(&timer);
                i += 1;
                if !ack {
                    break; // master NACK / STOP
                }
            }
            rd_bytes += i as u64;
        } else {
            writes += 1;
            let mut i = 0usize;
            while i < XFER_LEN {
                let d = match read_byte(&timer) {
                    Some(v) => v,
                    None => break,
                };
                mem[i % MEM_LEN] = d;
                i += 1;
                if !send_ack(&timer) {
                    break;
                }
            }
            wr_len = i;
            wr_bytes += i as u64;
        }
    }
}
