/*
  bus_stress.ino — UART + SPI + I2C mixed stress test for CW32L012.

  Wiring (all three buses are exercised in every round):

    UART1  PA02 (TX)  <->  PA03 (RX)
    SPI1   PA07 (MOSI) <-> PA06 (MISO)   (PA05 = SCK, PA04 = software CS)
    I2C1   PB06 (SCL) <->  PB10 (SCL)    (Wire  = I2C1 master)
    I2C1   PB07 (SDA) <->  PB11 (SDA)    (Wire1 = I2C2 slave, address 0x42)
    GND common between all devices.

  The DAPLink VCP is UART3 (PF06/PF07) at 9600 baud and is only the
  control/log port; it is not part of the stress path.

  Host protocol (9600 8N1 on the DAPLink VCP):

    START <seconds>\n   start the test (default 1800 s)
    STOP\n              stop early and print the final summary
    STAT lines are emitted every 60 s; the final line is STRESS_DONE.

  Build options required (the runner sets these in the FQBN):

    uart1=on,spi1=on,i2c1=on,i2c2=on

  A frequency menu is selected by the runner.  The sketch never changes
  the clock itself: every run is a separate compile/upload so the menu
  value and F_CPU, UART divider, SPI divider and I2C timing all agree.
*/

#include <Arduino.h>
#include <SPI.h>
#include <Wire.h>

static const uint8_t  kPayload       = 32;
static const uint8_t  kI2cAddress    = 0x42;
static const uint32_t kDefaultSeconds = 1800UL;

/* I2C2 slave mailbox, written from the Wire1 interrupt handlers. */
static volatile uint8_t  g_i2cRx[kPayload];
static volatile uint8_t  g_i2cRxLen;
static volatile uint32_t g_i2cSeq;

/* Deterministic pseudo-random payloads; every round uses a new seed. */
static uint32_t g_rng = 0x9E3779B9UL;

static uint32_t g_round;
static uint32_t g_uartBytes, g_spiBytes, g_i2cBytes;
static uint32_t g_uartErrors, g_spiErrors, g_i2cErrors;
static uint32_t g_firstUartError, g_firstSpiError, g_firstI2cError;

static bool     g_running;
static bool     g_stop;
static uint32_t g_startMs;
static uint32_t g_durationMs;
static uint32_t g_lastLogMs;

static uint32_t g_uartBaud;
static uint32_t g_spiHz;
static uint32_t g_i2cHz;

static uint32_t nextSeed()
{
    g_rng ^= g_rng << 13;
    g_rng ^= g_rng >> 17;
    g_rng ^= g_rng << 5;
    return g_rng;
}

static uint8_t patternByte(uint32_t seed, uint8_t index)
{
    uint32_t x = seed + ((uint32_t)index * 0x9E3779B9UL);
    x ^= x >> 16;
    x *= 0x7FEB352DUL;
    x ^= x >> 15;
    return (uint8_t)x;
}

static void fillPattern(uint8_t *buf, uint32_t seed)
{
    for (uint8_t i = 0; i < kPayload; i++) {
        buf[i] = patternByte(seed, i);
    }
}

/* ---------------------------------------------------------------- UART1 */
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

static void uartOnce()
{
    uint32_t seed = nextSeed();
    uint8_t tx[kPayload];
    uint8_t rx[kPayload];

    fillPattern(tx, seed);
    size_t sent = Serial1.write(tx, kPayload);
    size_t got  = Serial1.readBytes(rx, kPayload);

    if (sent != kPayload || got != kPayload || memcmp(tx, rx, kPayload) != 0) {
        if (g_uartErrors == 0) {
            g_firstUartError = (uint32_t)got | ((uint32_t)sent << 8);
        }
        g_uartErrors++;
        while (Serial1.available()) {
            (void)Serial1.read();
        }
        return;
    }

    g_uartBytes += kPayload;
}

/* ----------------------------------------------------------------- SPI1 */
static void spiOnce()
{
    uint32_t seed = nextSeed();
    uint8_t tx[kPayload];
    uint8_t expected[kPayload];

    fillPattern(tx, seed);
    memcpy(expected, tx, kPayload);

    digitalWrite(PA4, LOW);
    SPI.transfer(tx, kPayload);
    digitalWrite(PA4, HIGH);

    if (memcmp(tx, expected, kPayload) != 0) {
        if (g_spiErrors == 0) {
            g_firstSpiError = (uint32_t)tx[0] | ((uint32_t)expected[0] << 8);
        }
        g_spiErrors++;
        return;
    }

    g_spiBytes += kPayload;
}

/* ----------------------------------------------------------------- I2C */
static void onI2cReceive(int count)
{
    uint8_t n = (count > (int)kPayload) ? kPayload : (uint8_t)count;
    for (uint8_t i = 0; i < n; i++) {
        g_i2cRx[i] = (uint8_t)Wire1.read();
    }
    for (int i = (int)n; i < count; i++) {
        (void)Wire1.read();
    }
    g_i2cRxLen = n;
    g_i2cSeq++;
}

static void onI2cRequest()
{
    for (uint8_t i = 0; i < kPayload; i++) {
        Wire1.write((uint8_t)(g_i2cRx[i] ^ 0xA5));
    }
}

static void i2cOnce()
{
    uint32_t seed = nextSeed();
    uint8_t tx[kPayload];
    uint8_t rx[kPayload];

    fillPattern(tx, seed);

    Wire.beginTransmission(kI2cAddress);
    Wire.write(tx, kPayload);
    uint8_t status = Wire.endTransmission();
    if (status != 0) {
        if (g_i2cErrors == 0) {
            g_firstI2cError = status;
        }
        g_i2cErrors++;
        while (Wire.available()) {
            (void)Wire.read();
        }
        return;
    }

    uint8_t got = Wire.requestFrom((uint8_t)kI2cAddress, (uint8_t)kPayload);
    if (got != kPayload) {
        if (g_i2cErrors == 0) {
            g_firstI2cError = 0x100u | got;
        }
        g_i2cErrors++;
        while (Wire.available()) {
            (void)Wire.read();
        }
        return;
    }

    for (uint8_t i = 0; i < kPayload; i++) {
        rx[i] = (uint8_t)Wire.read();
        if (rx[i] != (uint8_t)(tx[i] ^ 0xA5)) {
            if (g_i2cErrors == 0) {
                g_firstI2cError = 0x200u | i;
            }
            g_i2cErrors++;
            return;
        }
    }

    g_i2cBytes += kPayload;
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
    Serial.println();
}

static void finish()
{
    g_running = false;

    uint32_t elapsed = (millis() - g_startMs) / 1000UL;
    bool pass = (g_uartErrors == 0) && (g_spiErrors == 0) &&
                (g_i2cErrors == 0) && (g_round > 0) &&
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
    printU32(" first_uart", g_firstUartError);
    printU32(" first_spi", g_firstSpiError);
    printU32(" first_i2c", g_firstI2cError);
    Serial.print(" status=");
    Serial.println(pass ? "PASS" : "FAIL");

    while (Serial.available()) {
        (void)Serial.read();
    }
}

/* Returns true when the host sent STOP. */
static void pollHost()
{
    while (Serial.available()) {
        char c = (char)Serial.read();
        if (c == 'S' || c == 's' || c == 'X' || c == 'x') {
            g_stop = true;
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

    if (F_CPU >= 24000000UL) {
        g_i2cHz = 400000UL;
    } else if (F_CPU >= 8000000UL) {
        g_i2cHz = 200000UL;
    } else {
        g_i2cHz = 100000UL;
    }

    g_spiHz = (uint32_t)(F_CPU / 4UL);
    if (g_spiHz > 24000000UL) {
        g_spiHz = 24000000UL;
    }

    Serial.print("STRESS_BOOT cpu=");
    Serial.print((unsigned long)F_CPU);
    printU32(" uart_baud", g_uartBaud);
    printU32(" spi_hz", g_spiHz);
    printU32(" i2c_hz", g_i2cHz);
    Serial.println();

    /* UART1 loopback: TX PA02 -> RX PA03. */
    Serial1.setPins(PA3, PA2);
    Serial1.begin(g_uartBaud);
    Serial1.setTimeout(100);
    while (Serial1.available()) {
        (void)Serial1.read();
    }

    /* SPI1 loopback: MOSI PA07 -> MISO PA06, CS PA04 toggled by software. */
    SPI.setPins(PA5, PA6, PA7);
    SPI.begin();
    SPI.beginTransaction(SPISettings(g_spiHz, MSBFIRST, SPI_MODE0));

    /* I2C2 is the slave, I2C1 is the master.  Both pairs are cross-wired. */
    Wire1.setPins(PB10, PB11);
    Wire1.begin(kI2cAddress);
    Wire1.onReceive(onI2cReceive);
    Wire1.onRequest(onI2cRequest);

    Wire.setPins(PB6, PB7);
    Wire.begin();
    Wire.setClock(g_i2cHz);

    waitForStart();
}

void loop()
{
    if (!g_running) {
        return;
    }

    pollHost();

    uartOnce();
    spiOnce();
    i2cOnce();
    g_round++;

    uint32_t now = millis();
    if ((uint32_t)(now - g_lastLogMs) >= 60000UL) {
        printStatus();
        g_lastLogMs = now;
    }

    if (g_stop || (uint32_t)(now - g_startMs) >= g_durationMs) {
        finish();
    }
}
