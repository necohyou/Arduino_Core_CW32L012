/*
  pins_arduino.h — CW32L012x8 Generic variant (LQFP48 / QFN48)

  Pin numbering: pin = (portIndex << 4) | pinNumber
     portIndex: A = 0, B = 1, C = 2, F = 3

  Board facts:
    - LED            : PC13 (active low on the core board, polarity left to sketch)
    - UART3 (Serial) : RX = PF06, TX = PF07  (AF2; PC14/PC15 freed for LSE)
                       the only bus instance enabled by default
    - UART1 (Serial1): RX = PA03, TX = PA02   (menu "UART1", off by default)
    - UART2 (Serial2): RX = PB01, TX = PB00   (menu "UART2", off by default)
    - SPI1 (SPI)     : SCK = PA05, MISO = PA06, MOSI = PA07, suggested CS = PA04
                       (menu "SPI1", off by default; CS is any GPIO)
    - SPI2           : SCK = PB13, MISO = PB14, MOSI = PB15  (menu "SPI2", off)
    - SPI3           : SCK = PA09, MISO = PA10, MOSI = PA11  (menu "SPI3", off;
                       PA10 is also the LPTIM PWM pad, so don't enable SPI3
                       and analogWrite on PA10 at the same time)
    - I2C1 (Wire)    : SCL = PB06, SDA = PB07  (menu "I2C1", off by default)
    - I2C2 (Wire1)   : SCL = PB10, SDA = PB11  (menu "I2C2", off by default)
      Every one of these pads is only a default: each instance can be moved
      with setPins() before begin() (see cores/arduino/PinMux.h).
    - HSE 32MHz      : PF00 (OSC_IN) / PF01 (OSC_OUT), controlled from user code via HAL
    - LSE 32.768kHz  : PC14/PC15 (free — Serial lives on PF06/PF07)
    - ADC1 channels  : A0..A11 = ADC1_IN0..IN11
        A0..A7 = PA0..PA7 (IN0..IN7), A8 = PB0 (IN8), A9 = PB1 (IN9),
        A10 = PB10 (IN10), A11 = PB2 (IN11). On-chip DAC is not used.
    - Hardware PWM / input-capture pins:
        PA10 : PWM out = LPTIM_OUT (AF5)   ; capture = ATIM_CH3 (AF7)
        PB00 : PWM out = HALLTIM_OUT (AF9) ; capture = GTIM1_CH3 (AF6)
        PB03 : PWM out = GTIM3_CH2 (AF8)   ; capture = GTIM2_CH2 (AF5)
      pulseIn() uses the capture timer on these three pins; on any other pin it
      falls back to pulseInLong().
*/

#pragma once
#include <stdint.h>

#define NUM_DIGITAL_PINS        56u
#define NUM_ANALOG_INPUTS       12u
#define PINS_COUNT              NUM_DIGITAL_PINS

/* ---- digital pin names -------------------------------------------------- */
#define PA0   0u
#define PA1   1u
#define PA2   2u
#define PA3   3u
#define PA4   4u
#define PA5   5u
#define PA6   6u
#define PA7   7u
#define PA8   8u
#define PA9   9u
#define PA10  10u
#define PA11  11u
#define PA12  12u
#define PA13  13u
#define PA14  14u
#define PA15  15u

#define PB0   16u
#define PB1   17u
#define PB2   18u
#define PB3   19u
#define PB4   20u
#define PB5   21u
#define PB6   22u
#define PB7   23u
#define PB8   24u
#define PB9   25u
#define PB10  26u
#define PB11  27u
#define PB12  28u
#define PB13  29u
#define PB14  30u
#define PB15  31u

#define PC13  45u
#define PC14  46u
#define PC15  47u

#define PF0   48u
#define PF1   49u
#define PF3   51u
#define PF6   54u
#define PF7   55u

/* zero-padded aliases matching the CW32L012 SPL naming (PB00, PA00, ...) */
#define PA00  PA0
#define PA01  PA1
#define PA02  PA2
#define PA03  PA3
#define PA04  PA4
#define PA05  PA5
#define PA06  PA6
#define PA07  PA7
#define PA08  PA8
#define PA09  PA9
#define PB00  PB0
#define PB01  PB1
#define PB02  PB2
#define PB03  PB3
#define PB04  PB4
#define PB05  PB5
#define PB06  PB6
#define PB07  PB7
#define PB08  PB8
#define PB09  PB9
#define PF00  PF0
#define PF01  PF1
#define PF03  PF3
#define PF06  PF6
#define PF07  PF7

/* board LED */
#define LED_BUILTIN             PC13

/* Serial is fixed to UART3 on PF06 (RX) / PF07 (TX), AF2 */
#define PIN_SERIAL_RX           PF06
#define PIN_SERIAL_TX           PF07
#define PIN_SERIAL3_RX          PIN_SERIAL_RX
#define PIN_SERIAL3_TX          PIN_SERIAL_TX

/* ---- default bus pads ---------------------------------------------------
   These are the pads each instance uses if the sketch does not call
   setPins()/setSCL()/setSDA() before begin().  The core's UARTClass / SPI /
   Wire objects take their defaults from these macros, so this block is the
   single source of truth.  Only UART3 (Serial) is switched on in the
   default menu set; UART1/UART2, SPI1..3 and I2C1/I2C2 are off until
   enabled in Tools. */
#define PIN_SERIAL1_TX          PA02    /* UART1, menu "UART1"  */
#define PIN_SERIAL1_RX          PA03
#define PIN_SERIAL2_TX          PB00    /* UART2, menu "UART2"  */
#define PIN_SERIAL2_RX          PB01

#define PIN_SPI_MOSI            PA07    /* SPI1, menu "SPI1"  */
#define PIN_SPI_SCK             PA05
#define PIN_SPI_MISO            PA06
#define PIN_SPI_SS              PA04    /* suggested CS, plain GPIO */
#define PIN_SPI_CS              PIN_SPI_SS

#define PIN_SPI2_MOSI           PB15    /* SPI2, menu "SPI2"  */
#define PIN_SPI2_SCK            PB13
#define PIN_SPI2_MISO           PB14
#define PIN_SPI2_SS             PB12    /* suggested CS */

#define PIN_SPI3_MOSI           PA11    /* SPI3, menu "SPI3"; PA10 is the
                                           LPTIM PWM pad as well         */
#define PIN_SPI3_SCK            PA09
#define PIN_SPI3_MISO           PA10
#define PIN_SPI3_SS             PA08    /* suggested CS */

#define PIN_WIRE_SDA            PB07    /* I2C1, menu "I2C1"  */
#define PIN_WIRE_SCL            PB06

#define PIN_WIRE1_SDA           PB11    /* I2C2, menu "I2C2"  */
#define PIN_WIRE1_SCL           PB10

/* standard variant accessors — same style as the SAMD variant.h files, so
   sketches and third-party libraries can write pinMode(SS, OUTPUT) or
   SPI.beginTransaction() with SCK/MISO/MOSI directly */
static const uint8_t SS   = PIN_SPI_SS;
static const uint8_t MOSI = PIN_SPI_MOSI;
static const uint8_t MISO = PIN_SPI_MISO;
static const uint8_t SCK  = PIN_SPI_SCK;
static const uint8_t SDA  = PIN_WIRE_SDA;
static const uint8_t SCL  = PIN_WIRE_SCL;

/* ---- analog inputs: A0..A11 = ADC1_IN0..IN11 --------------------------- */
#define PIN_A0   PA0
#define PIN_A1   PA1
#define PIN_A2   PA2
#define PIN_A3   PA3
#define PIN_A4   PA4
#define PIN_A5   PA5
#define PIN_A6   PA6
#define PIN_A7   PA7
#define PIN_A8   PB0
#define PIN_A9   PB1
#define PIN_A10  PB10
#define PIN_A11  PB2

#define A0   PIN_A0
#define A1   PIN_A1
#define A2   PIN_A2
#define A3   PIN_A3
#define A4   PIN_A4
#define A5   PIN_A5
#define A6   PIN_A6
#define A7   PIN_A7
#define A8   PIN_A8
#define A9   PIN_A9
#define A10  PIN_A10
#define A11  PIN_A11

#define analogInputToDigitalPin(p)  (p)

/* every pin is a valid interrupt source (one EXTI line per port bit),
   so pin number == interrupt number; Arduino API expects this macro */
#define digitalPinToInterrupt(p)    (p)

/* A0..A11 -> ADC1_IN0..IN11.  PA0..PA7 are contiguous, the rest are single pins. */
#define digitalPinToAnalogChannel(p) ((p) <= PA7 ? (uint8_t)(p) : \
                                      (p) == PB0  ? 8u  : \
                                      (p) == PB1  ? 9u  : \
                                      (p) == PB10 ? 10u : \
                                      (p) == PB2  ? 11u : 0xFFu)

/* ---- PWM (analogWrite) capable pins ------------------------------------ */
#define PIN_PWM_PA10            PA10    /* LPTIM_OUT   */
#define PIN_PWM_PB00            PB00    /* HALLTIM_OUT */
#define PIN_PWM_PB03            PB03    /* GTIM3_CH2   */
#define digitalPinHasPWM(p)     (((p) == PA10) || ((p) == PB00) || ((p) == PB03))

/* ---- hardware input-capture pins (pulseIn) ----------------------------- */
#define digitalPinHasIC(p)      (((p) == PA10) || ((p) == PB00) || ((p) == PB03))

/* ---- pin decoding ------------------------------------------------------
   Bits present on each port: A/B all 16, C only 13..15, F only 0/1/3/6/7. */
#define digitalPinToPort(p)     ((uint8_t)((p) >> 4))
#define digitalPinToBitMask(p)  ((uint16_t)(1u << ((p) & 0x0Fu)))

#define CW_PORT_BITS(port)      ((port) == 0u ? 0xFFFFu : \
                                 (port) == 1u ? 0xFFFFu : \
                                 (port) == 2u ? 0xE000u : /* PC13..PC15 */ \
                                                0x00CBu)  /* PF0,1,3,6,7 */

#define digitalPinIsValid(p)    ((uint8_t)(p) < NUM_DIGITAL_PINS && \
                                 ((CW_PORT_BITS((uint8_t)(p) >> 4) >> ((uint8_t)(p) & 0x0Fu)) & 1u))

/* ---- fast pin I/O (port register access) -------------------------------
   Third-party libraries (Adafruit_BusIO among them) drive CS/CLK through
   these, e.g.  *portOutputRegister(port) |= mask;  /  &= ~mask;
   CW32's ODR is one bit per pin and writable, so a plain read-modify-write
   works; IDR is the read side. */
#include "cw32l012.h"   /* GPIO_TypeDef: this header is also pulled in from
                           PinMux.h before Arduino.h reaches the register map */

#ifdef __cplusplus
extern "C" {
#endif
GPIO_TypeDef *cw_gpio_port(uint8_t port);
#ifdef __cplusplus
}
#endif

static inline volatile uint32_t *portOutputRegister(uint8_t port)
{
    return &cw_gpio_port(port)->ODR;
}

static inline volatile uint32_t *portInputRegister(uint8_t port)
{
    /* IDR is declared __IM (read-only); drop the qualifier so libraries that
       type the pointer as plain "volatile uint32_t *" still compile. */
    return (volatile uint32_t *)&cw_gpio_port(port)->IDR;
}
