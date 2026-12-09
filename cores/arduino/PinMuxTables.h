/*
  PinMuxTables.h — pin / alternate-function table for the CW32L012x8 core.

  GENERATED FILE — do not edit by hand.
  Regenerate with:  pwsh -File extras\gen_pinmux.ps1
  Source of truth : mcu/inc/cw32l012_gpio.h (SPL AFx macros,
                   which mirror datasheet tables 5-3 .. 5-5 and the GPIOF
                   pin definitions).

  Layout: kPinAf[] is grouped by PinFunction, kPinAfIndex[] holds the first
  entry of every function (and one past the last), so the lookup for a
  function only ever touches its own few entries.
*/

#pragma once

#include <stdint.h>
#include "pins_arduino.h"

namespace cw {

enum class PinFunction : uint8_t {
    None = 0,
    UART1_CTS,
    UART1_RTS,
    UART1_RXD,
    UART1_TXD,
    UART2_CTS,
    UART2_RTS,
    UART2_RXD,
    UART2_TXD,
    UART3_CTS,
    UART3_RTS,
    UART3_RXD,
    UART3_TXD,
    I2C1_SCL,
    I2C1_SDA,
    I2C2_SCL,
    I2C2_SDA,
    SPI1_SCK,
    SPI1_MISO,
    SPI1_MOSI,
    SPI1_CS,
    SPI2_SCK,
    SPI2_MISO,
    SPI2_MOSI,
    SPI2_CS,
    SPI3_SCK,
    SPI3_MISO,
    SPI3_MOSI,
    SPI3_CS,
    _Count
};

struct PinAf {
    uint8_t pin;   /* Arduino pin number (port << 4 | bit) */
    uint8_t af;    /* alternate-function number 0..15 */
};

/* 133 entries
   UART1: 9 RX + 9 TX, UART2: 8 RX + 8 TX, UART3: 9 RX + 8 TX,
   I2C1: 9 SCL + 9 SDA, I2C2: 3 + 3, SPI1: 4 x 4, SPI2/SPI3: 3 x 4 */
constexpr PinAf kPinAf[] = {
    { PA00, 1u },           { PA11, 1u },           { PF06, 1u },
    { PA01, 1u },           { PA12, 1u },           { PF07, 1u },
    { PA03, 1u },           { PA10, 1u },           { PA13, 1u },
    { PA15, 1u },           { PB00, 1u },           { PB07, 1u },
    { PB11, 1u },           { PC14, 1u },           { PF00, 1u },
    { PA02, 1u },           { PA09, 1u },           { PA14, 1u },
    { PB01, 1u },           { PB03, 1u },           { PB06, 1u },
    { PB12, 1u },           { PC15, 1u },           { PF01, 1u },
    { PA14, 3u },           { PB02, 2u },           { PB04, 2u },
    { PF06, 3u },           { PA13, 3u },           { PB05, 2u },
    { PB10, 2u },           { PF07, 3u },           { PA03, 2u },
    { PA06, 1u },           { PA15, 2u },           { PB01, 2u },
    { PB06, 2u },           { PB08, 1u },           { PB13, 1u },
    { PC14, 2u },           { PA02, 2u },           { PA07, 1u },
    { PB00, 2u },           { PB03, 2u },           { PB07, 2u },
    { PB09, 1u },           { PB14, 1u },           { PC15, 2u },
    { PB03, 4u },           { PC14, 3u },           { PB04, 4u },
    { PC15, 3u },           { PA00, 2u },           { PA05, 1u },
    { PA09, 2u },           { PA14, 2u },           { PB05, 1u },
    { PB09, 2u },           { PB10, 1u },           { PB15, 1u },
    { PF06, 2u },           { PA01, 2u },           { PA04, 1u },
    { PA08, 1u },           { PA13, 2u },           { PB02, 1u },
    { PB04, 1u },           { PB08, 2u },           { PF07, 2u },
    { PA04, 2u },           { PA09, 4u },           { PA14, 4u },
    { PB06, 3u },           { PB08, 3u },           { PB10, 3u },
    { PC15, 4u },           { PF01, 4u },           { PF06, 4u },
    { PA05, 2u },           { PA10, 4u },           { PA13, 4u },
    { PB07, 3u },           { PB09, 3u },           { PB11, 3u },
    { PC14, 4u },           { PF00, 4u },           { PF07, 4u },
    { PB00, 8u },           { PB10, 8u },           { PF06, 8u },
    { PB01, 8u },           { PB11, 8u },           { PF07, 8u },
    { PA05, 3u },           { PA10, 3u },           { PB03, 3u },
    { PB13, 3u },           { PA06, 3u },           { PA11, 3u },
    { PB04, 3u },           { PB14, 3u },           { PA07, 3u },
    { PA12, 3u },           { PB05, 3u },           { PB15, 3u },
    { PA04, 3u },           { PA09, 3u },           { PA15, 3u },
    { PB12, 3u },           { PA02, 8u },           { PA15, 9u },
    { PB13, 8u },           { PA00, 8u },           { PB03, 9u },
    { PB14, 8u },           { PA01, 8u },           { PB04, 9u },
    { PB15, 8u },           { PA03, 8u },           { PB12, 8u },
    { PF07, 9u },           { PA09, 8u },           { PB08, 8u },
    { PF00, 8u },           { PA10, 8u },           { PB07, 8u },
    { PC14, 8u },           { PA11, 8u },           { PB06, 8u },
    { PC15, 8u },           { PA08, 8u },           { PB09, 8u },
    { PF01, 8u },
};

/* first entry of each PinFunction (None has no entries, so slots 0 and 1
   are both 0), plus one past the end: _Count + 2 entries in total */
constexpr uint8_t kPinAfIndex[] = {
    0, 0, 3, 6, 15, 24, 28, 32, 40, 48, 50, 52, 61, 69, 78, 87, 90, 93, 97, 101, 105, 109, 112, 115, 118, 121, 124, 127, 130, 133,
};
static_assert(sizeof(kPinAfIndex) == (unsigned)PinFunction::_Count + 1, "kPinAfIndex must cover None.._Count");

struct PinAfTable {
    const PinAf *pins;
    uint8_t    count;
};

constexpr PinAfTable pinFunctionTable(PinFunction f)
{
    unsigned u = (unsigned)f;
    if (u >= (unsigned)PinFunction::_Count) {
        return { nullptr, 0 };
    }
    return { kPinAf + kPinAfIndex[u], (uint8_t)(kPinAfIndex[u + 1] - kPinAfIndex[u]) };
}

/* Alternate-function number of `pin` when it is routed to `f`;
   -1 when that pin cannot carry that function.  constexpr, so a
   compile-time constant pair folds away completely. */
constexpr int lookupAf(PinFunction f, uint8_t pin)
{
    PinAfTable t = pinFunctionTable(f);
    for (uint8_t i = 0; i < t.count; i++) {
        if (t.pins[i].pin == pin) {
            return (int)t.pins[i].af;
        }
    }
    return -1;
}

} // namespace cw
