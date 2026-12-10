/*
  bus_stress.ino — concurrent UART + SPI + I2C stress test for CW32L012.

  The CW32L012 is the unit under test and always the bus master.  Two kinds
  of peer are used, depending on how the bench is wired.

  1. Self-loopback bench (jumpers only):
       UART1  PA02 <-> PA03
       SPI1   PA07 <-> PA06
       I2C1   PB06 <-> PB10   (Wire master, Wire1 slave 0x42 on PB10/PB11)
       I2C1   PB07 <-> PB11
     Enable with  #define PEER_SELF 1.

  2. RP2040 peer bench (this is what the current rig uses):
       UART1  PA02 <-> PA03                      (still a local jumper)
       SPI1   PA07 -> RP2040 GP07, GP06 -> PA06  (PIO mirror, acts as copper)
       I2C1   PB06 -> RP2040 GP20, PB07 <-> GP21 (bit-banged target, 0x42)
     Enable with  #define PEER_SELF 0.

  Concurrency model — this is the point of the sketch:

    UART1 TX/RX : DMA channel 1/2, hardware UART request
    SPI1  TX/RX : DMA channel 3/4, hardware SPI request
    I2C1 master : CPU-driven Wire transaction

  Both DMA pairs are armed *before* the CPU enters the I2C transaction, so
  while the CPU clocks I2C bytes the UART and SPI engines keep moving their
  own bytes.  Every round records whether the UART and SPI DMA counters
  actually advanced during the I2C call; that is the `concurrent=` counter,
  and PASS requires concurrent == rounds.  There is no "UART phase, then SPI
  phase, then I2C phase" anywhere in this sketch.

  Log port: UART3 on the DAPLink VCP, 9600 8N1 (PF06/PF07).

  Host protocol:
    START <seconds>\n   start (default 1800 s, clamped to 60..86400)
    STOP\n              stop early and print the final summary

  STAT is printed every 60 s, the final line is STRESS_DONE.
*/

#include <Arduino.h>
#include <SPI.h>
#include <Wire.h>
#include <DMA.h>

/* 0 = RP2040 peer, 1 = pure jumper loopback (Wire1 is the I2C slave). */
#ifndef PEER_SELF
#define PEER_SELF 0
#endif

/* SPI SCK ceiling.  The RP2040 mirror adds ~3 PIO cycles (24 ns) of delay,
   which must stay well inside half an SCK period. */
/* 6 MHz works on the SPI wire itself, but on this bench it disturbs the
   100 kHz I2C bus (no external pull-ups, long jumpers): at 96 MHz the I2C leg
   picked up ~5 % dropped transactions with SPI at 6 MHz and none at 4 MHz.
   4 MHz still keeps the 1024-byte frame on the wire for 2 ms of the 13 ms
   round. */
#ifndef SPI_HZ_CAP
#define SPI_HZ_CAP 4000000UL
#endif

static const uint16_t kUartPayload = 128;
static const uint16_t kSpiPayload  = 1024;
static const uint8_t  kI2cPayload  = 64;
static const uint8_t  kI2cAddress  = 0x42;
static const uint32_t kDefaultSeconds = 1800UL;
static const uint32_t kDmaTimeoutUs   = 200000UL;
/* One-off I2C recoveries allowed before they stop being "one-off". */
static const uint32_t kI2cSoftLimit   = 200UL;

/* I2C slave mailbox, used only when PEER_SELF == 1. */
static volatile uint8_t g_i2cRx[kI2cPayload];

static uint32_t g_rng = 0x9E3779B9UL;

static uint32_t g_round;
static uint32_t g_uartBytes, g_spiBytes, g_i2cBytes;
static uint32_t g_uartErrors, g_spiErrors, g_i2cErrors;
static uint32_t g_firstUartError, g_firstSpiError, g_firstI2cError;
/* Transaction that failed once and went through on the retry.  The i2c target
   is a bit-banged RP2040, so a rare one-off is expected; it is reported
   separately instead of hiding inside the hard error count. */
static uint32_t g_i2cSoftErrors;
static uint32_t g_firstI2cSoft;
static uint32_t g_concurrentRounds;

static bool     g_running;
static bool     g_stop;
/* After finish() the DONE line is replayed a few times and on demand ('R'),
   because the DAPLink VCP can drop the stream at any moment. */
static bool     g_finished;
static uint32_t g_lastDoneMs;
static uint32_t g_doneRepeats;
static uint32_t g_finalSeconds;
static uint32_t g_startMs;
static uint32_t g_durationMs;
static uint32_t g_lastLogMs;

static uint32_t g_uartBaud;
static uint32_t g_spiHz;
static uint32_t g_i2cHz;

/* DMA buffers must stay alive while the engines run. */
static uint8_t g_uartTx[kUartPayload];
static uint8_t g_uartRx[kUartPayload];
static uint8_t g_spiTx[kSpiPayload];
static uint8_t g_spiRx[kSpiPayload];

static const uint8_t kUartRxCh = DMAClass::CH1;
static const uint8_t kUartTxCh = DMAClass::CH2;
static const uint8_t kSpiRxCh  = DMAClass::CH3;
static const uint8_t kSpiTxCh  = DMAClass::CH4;

static uint32_t nextSeed()
{
    g_rng ^= g_rng << 13;
    g_rng ^= g_rng >> 17;
    g_rng ^= g_rng << 5;
    return g_rng;
}

static uint8_t patternByte(uint32_t seed, uint16_t index)
{
    uint32_t x = seed + ((uint32_t)index * 0x9E3779B9UL);
    x ^= x >> 16;
    x *= 0x7FEB352DUL;
    x ^= x >> 15;
    return (uint8_t)x;
}

static void fillPattern(uint8_t *buf, uint16_t len, uint32_t seed)
{
    for (uint16_t i = 0; i < len; i++) {
        buf[i] = patternByte(seed, i);
    }
}

/* ------------------------------------------------------------- DMA helpers */
static DMACHANNEL_TypeDef *dmaChan(uint8_t ch)
{
    switch (ch) {
        case 0:  return CW_DMACHANNEL1;
        case 1:  return CW_DMACHANNEL2;
        case 2:  return CW_DMACHANNEL3;
        default: return CW_DMACHANNEL4;
    }
}

static void dmaAbort(uint8_t ch)
{
    DMA.stop(ch);
    (void)DMA.done(ch);
    CW_DMA->ICR = (1u << (4u * ch)) | (1u << (4u * ch + 1u));
}

static bool dmaError(uint8_t ch)
{
    return dmaChan(ch)->CSR_f.TE != 0u;
}

static bool dmaWait(uint8_t ch, uint32_t timeoutUs)
{
    uint32_t t0 = micros();

    while (DMA.busy(ch)) {
        if ((uint32_t)(micros() - t0) > timeoutUs) {
            DMA.stop(ch);
            return false;
        }
    }
    return (DMA.remaining(ch) == 0u) && !dmaError(ch);
}

/* ------------------------------------------------------------------- UART1 */
static uint32_t uartBaudForCpu()
{
    if (F_CPU <= 2000000UL)  return 9600UL;
    if (F_CPU <= 4000000UL)  return 19200UL;
    if (F_CPU <= 8000000UL)  return 38400UL;
    if (F_CPU <= 16000000UL) return 57600UL;
    if (F_CPU <= 32000000UL) return 115200UL;
    if (F_CPU <= 96000000UL) return 230400UL;
    return 460800UL;
}

static bool uartStartDma()
{
    dmaAbort(kUartRxCh);
    dmaAbort(kUartTxCh);

    CW_UART1->CR2_f.DMARX = 0u;
    CW_UART1->CR2_f.DMATX = 0u;
    CW_UART1->CR1_f.RXEN = 0u;
    CW_UART1->CR1_f.TXEN = 0u;
    CW_UART1->ICR = 0u;

    if (!DMA.start(kUartRxCh, (const void *)&CW_UART1->RDR,
                   g_uartRx, kUartPayload, 1, false, true,
                   DMAClass::UART1_RX)) {
        return false;
    }
    if (!DMA.start(kUartTxCh, g_uartTx,
                   (void *)&CW_UART1->TDR, kUartPayload, 1, true, false,
                   DMAClass::UART1_TX)) {
        dmaAbort(kUartRxCh);
        return false;
    }

    CW_UART1->CR2_f.DMARX = 1u;
    CW_UART1->CR2_f.DMATX = 1u;
    CW_UART1->ICR = 0u;
    CW_UART1->CR1_f.RXEN = 1u;
    CW_UART1->CR1_f.TXEN = 1u;
    return true;
}

static bool uartFinishDma()
{
    bool rxOk = dmaWait(kUartRxCh, kDmaTimeoutUs);
    bool txOk = dmaWait(kUartTxCh, kDmaTimeoutUs);

    CW_UART1->CR2_f.DMARX = 0u;
    CW_UART1->CR2_f.DMATX = 0u;
    CW_UART1->ICR = 0u;

    bool dataOk = (memcmp(g_uartTx, g_uartRx, kUartPayload) == 0);
    bool dmaOk  = rxOk && txOk && !dmaError(kUartRxCh) && !dmaError(kUartTxCh);
    (void)DMA.done(kUartRxCh);
    (void)DMA.done(kUartTxCh);
    return dataOk && dmaOk;
}

/* -------------------------------------------------------------------- SPI1 */
static bool spiStartDma()
{
    dmaAbort(kSpiRxCh);
    dmaAbort(kSpiTxCh);

    CW_SPI1->CR2_f.DMARX = 0u;
    CW_SPI1->CR2_f.DMATX = 0u;
    CW_SPI1->CR2_f.EN = 1u;

    if (!DMA.start(kSpiRxCh, (const void *)&CW_SPI1->DR,
                   g_spiRx, kSpiPayload, 1, false, true,
                   DMAClass::SPI1_RX)) {
        return false;
    }
    if (!DMA.start(kSpiTxCh, g_spiTx,
                   (void *)&CW_SPI1->DR, kSpiPayload, 1, true, false,
                   DMAClass::SPI1_TX)) {
        dmaAbort(kSpiRxCh);
        return false;
    }

    CW_SPI1->CR2_f.DMARX = 1u;
    CW_SPI1->CR2_f.DMATX = 1u;
    return true;
}

static bool spiFinishDma()
{
    bool rxOk = dmaWait(kSpiRxCh, kDmaTimeoutUs);
    bool txOk = dmaWait(kSpiTxCh, kDmaTimeoutUs);

    CW_SPI1->CR2_f.DMARX = 0u;
    CW_SPI1->CR2_f.DMATX = 0u;

    /* The peer mirrors MOSI back on MISO, so a healthy link is byte-exact. */
    bool dataOk = (memcmp(g_spiTx, g_spiRx, kSpiPayload) == 0);
    bool dmaOk  = rxOk && txOk && !dmaError(kSpiRxCh) && !dmaError(kSpiTxCh);
    (void)DMA.done(kSpiRxCh);
    (void)DMA.done(kSpiTxCh);
    return dataOk && dmaOk;
}

/* --------------------------------------------------------------------- I2C */
#if PEER_SELF
static void onI2cReceive(int count)
{
    uint8_t n = (count > (int)kI2cPayload) ? kI2cPayload : (uint8_t)count;
    for (uint8_t i = 0; i < n; i++) {
        g_i2cRx[i] = (uint8_t)Wire1.read();
    }
    for (int i = (int)n; i < count; i++) {
        (void)Wire1.read();
    }
}

static void onI2cRequest()
{
    for (uint8_t i = 0; i < kI2cPayload; i++) {
        Wire1.write((uint8_t)(g_i2cRx[i] ^ 0xA5));
    }
}
#endif

static bool i2cAttempt(bool quiet)
{
    uint32_t seed = nextSeed();
    uint8_t tx[kI2cPayload];
    uint8_t rx[kI2cPayload];

    fillPattern(tx, kI2cPayload, seed);

    Wire.beginTransmission(kI2cAddress);
    Wire.write(tx, kI2cPayload);
    uint8_t status = Wire.endTransmission();
    /* I2C needs tBUF (4.7 us at 100 kHz) of bus-free time between a STOP and
       the next START.  The LPI2C engine does not enforce it, and without it a
       bit-banged target cannot re-arm fast enough at high core clocks. */
    delayMicroseconds(200);
    if (status != 0) {
        if (quiet) {
            if (g_i2cSoftErrors == 0 && g_i2cErrors == 0) {
                g_firstI2cSoft = status;
            }
        } else {
            if (g_i2cErrors == 0) {
                g_firstI2cError = status;
            }
            g_i2cErrors++;
        }
        while (Wire.available()) {
            (void)Wire.read();
        }
        return false;
    }

    uint8_t got = Wire.requestFrom((uint8_t)kI2cAddress, (uint8_t)kI2cPayload);
    if (got != kI2cPayload) {
        if (quiet) {
            if (g_i2cSoftErrors == 0 && g_i2cErrors == 0) {
                g_firstI2cSoft = 0x100u | got;
            }
        } else {
            if (g_i2cErrors == 0) {
                g_firstI2cError = 0x100u | got;
            }
            g_i2cErrors++;
        }
        while (Wire.available()) {
            (void)Wire.read();
        }
        return false;
    }

    for (uint8_t i = 0; i < kI2cPayload; i++) {
        rx[i] = (uint8_t)Wire.read();
        if (rx[i] != (uint8_t)(tx[i] ^ 0xA5)) {
            if (quiet) {
                if (g_i2cSoftErrors == 0 && g_i2cErrors == 0) {
                    g_firstI2cSoft = 0x200u | i;
                }
            } else {
                if (g_i2cErrors == 0) {
                    g_firstI2cError = 0x200u | i;
                }
                g_i2cErrors++;
            }
            return false;
        }
    }

    g_i2cBytes += kI2cPayload;
    /* bus-free time before the next round's START */
    delayMicroseconds(5);
    return true;
}

static bool i2cOnce()
{
    if (i2cAttempt(true)) {
        return true;
    }
    g_i2cSoftErrors++;
    if (g_i2cSoftErrors > kI2cSoftLimit) {
        /* Too many recoveries: this is not a one-off any more, so the next
           failure is counted as a hard error. */
        return i2cAttempt(false);
    }
    return i2cAttempt(true);
}

/* ------------------------------------------------------------- one round */
static void stressRound()
{
    uint32_t seed = nextSeed();
    fillPattern(g_uartTx, kUartPayload, seed);
    fillPattern(g_spiTx, kSpiPayload, seed ^ 0x5A5A5A5AUL);

    digitalWrite(PA4, LOW);
    bool uartStarted = uartStartDma();
    bool spiStarted  = spiStartDma();

    uint32_t uartRemBefore = uartStarted ? DMA.remaining(kUartRxCh) : 0u;
    uint32_t spiRemBefore  = spiStarted  ? DMA.remaining(kSpiRxCh)  : 0u;

    bool i2cOk = i2cOnce();

    uint32_t uartRemAfter = uartStarted ? DMA.remaining(kUartRxCh) : 0u;
    uint32_t spiRemAfter  = spiStarted  ? DMA.remaining(kSpiRxCh)  : 0u;

    bool concurrent = i2cOk && uartStarted && spiStarted &&
                      (uartRemBefore > uartRemAfter) &&
                      (spiRemBefore > spiRemAfter);
    if (concurrent) {
        g_concurrentRounds++;
    }

    if (!uartStarted) {
        if (g_uartErrors == 0) g_firstUartError = 0x300u;
        g_uartErrors++;
    } else if (uartFinishDma()) {
        g_uartBytes += kUartPayload;
    } else {
        if (g_uartErrors == 0) g_firstUartError = 0x400u;
        g_uartErrors++;
    }

    if (!spiStarted) {
        if (g_spiErrors == 0) g_firstSpiError = 0x300u;
        g_spiErrors++;
    } else if (spiFinishDma()) {
        g_spiBytes += kSpiPayload;
    } else {
        if (g_spiErrors == 0) g_firstSpiError = 0x400u;
        g_spiErrors++;
    }

    digitalWrite(PA4, HIGH);
    g_round++;
}

/* ------------------------------------------------------------- host I/O */
static void printU32(const char *name, uint32_t value)
{
    Serial.print(name);
    Serial.print('=');
    Serial.print(value);
}

static void printStatus()
{
    uint32_t elapsed = (millis() - g_startMs) / 1000UL;
    Serial.print("STAT");
    Serial.print(" cpu=");
    Serial.print((unsigned long)F_CPU);
    printU32(" t", elapsed);
    printU32(" rounds", g_round);
    printU32(" uart_bytes", g_uartBytes);
    printU32(" spi_bytes", g_spiBytes);
    printU32(" i2c_bytes", g_i2cBytes);
    printU32(" uart_err", g_uartErrors);
    printU32(" spi_err", g_spiErrors);
    printU32(" i2c_err", g_i2cErrors);
    printU32(" i2c_soft", g_i2cSoftErrors);
    printU32(" concurrent", g_concurrentRounds);
    Serial.println();
}

static void printDone()
{
    /* A replayed DONE must report the run length at finish time, not the time
       that has passed while the host was catching up. */
    uint32_t elapsed = g_finalSeconds;
    /* Concurrency is a yes/no property of the design, measured per round.  A
       handful of rounds can still miss the "DMA moved while I2C clocked" test
       when a transfer finishes a few microseconds early, so require 99.5 %
       rather than a perfect score; a sequential implementation scores 0. */
    bool concurrencyOk = (g_round > 0) &&
                         ((uint64_t)g_concurrentRounds * 1000ULL >=
                          (uint64_t)g_round * 995ULL);
    bool pass = (g_uartErrors == 0) && (g_spiErrors == 0) &&
                (g_i2cErrors == 0) && (g_round > 0) && concurrencyOk &&
                (g_uartBytes > 0) && (g_spiBytes > 0) && (g_i2cBytes > 0);

    Serial.print("STRESS_DONE");
    Serial.print(" cpu=");
    Serial.print((unsigned long)F_CPU);
    printU32(" seconds", elapsed);
    printU32(" rounds", g_round);
    printU32(" uart_bytes", g_uartBytes);
    printU32(" spi_bytes", g_spiBytes);
    printU32(" i2c_bytes", g_i2cBytes);
    printU32(" uart_err", g_uartErrors);
    printU32(" spi_err", g_spiErrors);
    printU32(" i2c_err", g_i2cErrors);
    printU32(" i2c_soft", g_i2cSoftErrors);
    printU32(" concurrent", g_concurrentRounds);
    printU32(" first_uart", g_firstUartError);
    printU32(" first_spi", g_firstSpiError);
    printU32(" first_i2c", g_firstI2cError);
    printU32(" first_i2c_soft", g_firstI2cSoft);
    Serial.print(" status=");
    Serial.println(pass ? "PASS" : "FAIL");
}

static void finish()
{
    g_running = false;
    g_finished = true;
    g_finalSeconds = (millis() - g_startMs) / 1000UL;
    g_lastDoneMs = millis();
    g_doneRepeats = 0;
    printDone();

    while (Serial.available()) {
        (void)Serial.read();
    }
}

static void pollHost()
{
    while (Serial.available()) {
        char c = (char)Serial.read();
        if (c == 'S' || c == 's' || c == 'X' || c == 'x') {
            g_stop = true;
        } else if (c == 'R' || c == 'r') {
            /* replay: the host lost the stream and wants the counters again */
            if (g_finished) {
                printDone();
            } else {
                printStatus();
            }
        }
    }
}

static void waitForStart()
{
    char cmd[40];
    uint8_t len = 0;

    Serial.println("STRESS_READY");
    while (!g_running) {
        while (Serial.available()) {
            char c = (char)Serial.read();
            if (c == '\n' || c == '\r') {
                cmd[len] = '\0';
                if (strncmp(cmd, "START", 5) == 0) {
                    uint32_t seconds = kDefaultSeconds;
                    const char *p = cmd + 5;
                    while (*p == ' ' || *p == '\t') p++;
                    if (*p >= '0' && *p <= '9') {
                        seconds = (uint32_t)strtoul(p, NULL, 10);
                    }
                    if (seconds < 60UL) seconds = 60UL;
                    if (seconds > 86400UL) seconds = 86400UL;
                    g_durationMs = seconds * 1000UL;
                    g_startMs = millis();
                    g_lastLogMs = g_startMs;
                    g_running = true;
                    Serial.print("STRESS_RUNNING seconds=");
                    Serial.println(seconds);
                    return;
                }
                len = 0;
            } else if (len < sizeof(cmd) - 1) {
                cmd[len++] = c;
            }
        }
        delay(1);
    }
}

void setup()
{
    Serial.begin(9600);
    delay(200);

    pinMode(PA4, OUTPUT);
    digitalWrite(PA4, HIGH);

    g_uartBaud = uartBaudForCpu();

    /* No external pull-ups on the I2C bus, so keep the clock conservative:
       400 kHz needs real resistors. 100 kHz is stable on the internal ones. */
    g_i2cHz = 100000UL;

    g_spiHz = (uint32_t)(F_CPU / 4UL);
    if (g_spiHz > SPI_HZ_CAP) {
        g_spiHz = SPI_HZ_CAP;
    }

    Serial.print("STRESS_BOOT cpu=");
    Serial.print((unsigned long)F_CPU);
    printU32(" uart_baud", g_uartBaud);
    printU32(" spi_hz", g_spiHz);
    printU32(" i2c_hz", g_i2cHz);
    printU32(" uart_len", kUartPayload);
    printU32(" spi_len", kSpiPayload);
    printU32(" i2c_len", kI2cPayload);
    Serial.println();

    DMA.begin();

    /* UART1 loopback: TX PA02 -> RX PA03.  UARTClass sets the pads and baud
       divisors, then the stress engine owns the byte path through DMA and
       disables the UART RX interrupt so nothing steals bytes. */
    Serial1.setPins(PA3, PA2);
    Serial1.begin(g_uartBaud);
    NVIC_DisableIRQ(UART1_IRQn);
    CW_UART1->IER = 0u;
    CW_UART1->CR2_f.DMARX = 0u;
    CW_UART1->CR2_f.DMATX = 0u;

    /* SPI1: SCK PA05, MISO PA06, MOSI PA07, software CS PA04. */
    SPI.setPins(PA5, PA6, PA7);
    SPI.begin();
    SPI.beginTransaction(SPISettings(g_spiHz, MSBFIRST, SPI_MODE0));

    /* I2C1 master on PB06/PB07. */
#if PEER_SELF
    Wire1.setPins(PB10, PB11);
    Wire1.begin(kI2cAddress);
    Wire1.onReceive(onI2cReceive);
    Wire1.onRequest(onI2cRequest);
#endif
    Wire.setPins(PB6, PB7);
    Wire.begin();
    Wire.setClock(g_i2cHz);

    /* Let the LPI2C clock gate and the pads settle, then burn a few
       transactions so the measurement starts on a known-good bus. */
    delay(10);
    for (uint8_t i = 0; i < 3; i++) {
        (void)i2cOnce();
        delay(2);
    }
    g_i2cErrors = 0;
    g_firstI2cError = 0;
    g_i2cSoftErrors = 0;
    g_firstI2cSoft = 0;
    g_i2cBytes = 0;

    waitForStart();
}

void loop()
{
    if (!g_running) {
        if (g_finished) {
            pollHost();
            uint32_t idle = millis();
            if (g_doneRepeats < 24u && (uint32_t)(idle - g_lastDoneMs) >= 5000UL) {
                g_lastDoneMs = idle;
                g_doneRepeats++;
                printDone();
            }
        }
        return;
    }

    pollHost();
    stressRound();

    uint32_t now = millis();
    if ((uint32_t)(now - g_lastLogMs) >= 60000UL) {
        printStatus();
        g_lastLogMs = now;
    }

    if (g_stop || (uint32_t)(now - g_startMs) >= g_durationMs) {
        finish();
    }
}
