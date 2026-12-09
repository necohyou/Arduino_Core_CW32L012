/*
  ClockManager.h — the one clock object of the CW32L012x8 Arduino core.

  Every frequency the core or a library needs comes from here, and every
  clock-gating / divider decision is made here.  The object models the chip's
  clock tree (UM V1.4, fig. 4-1):

      HSIOSC 96 MHz RC --/1..32 (SYSCTRL_HSI.DIV)--> HSI --+
      HSE 4..32 MHz crystal -----------------------> HSE --+--> SYSCLK (CR0.SYSCLK)
                                                          --> /1..128 (HCLKPRS) --> HCLK  (core, SysTick, AHB)
                                                          --> /1..8   (PCLKPRS) --> PCLK  (APB peripherals)

  There is no PLL on this chip.  The "72 / 64 MHz (unsafe)" menu entries are an
  HSIOSC whose RC TRIM is calibrated at boot (clock_cal.cpp) to a lower
  frequency; the result is published to this object with setHsiOscHz().

  RTC is deliberately *not* part of this object: the RTC runs from LSI / LSE
  independently of the system clock (see wiring.cpp and the RTC library).

  Usage from a sketch:
      Clock.hclkHz();                         // 24000000 on the default menu
      Clock.pclkHz();                         // bus clock of the APB peripherals
      TimerConfig t = Clock.timerConfig(10000);   // best PSC/ARR for 10 kHz
      GTIM3->PSC = t.prescaler - 1;  GTIM3->ARR = t.period - 1;
      Clock.setConfig(cfg);                   // switch SYSCLK at run time

  The C API at the bottom mirrors the class for the core's C translation units.
*/

#pragma once

#include <stdint.h>
#include "cw32l012.h"

/* ---------------------------------------------------------------------- */
/* plain C types (shared by the class and the C API)                        */
/* ---------------------------------------------------------------------- */

/* SYSCTRL_CR0.SYSCLK field values */
typedef enum {
    CW_SYSCLK_HSI = 0,    /* HSIOSC / HSI divider            */
    CW_SYSCLK_HSE = 1     /* external crystal / clock input  */
} SysclkSource;

/* Peripheral clock gates (SYSCTRL_AHBEN / APBEN1 / APBEN2).
   Value = (bus << 5) | bit, so the enable/reset register and the mask can
   be derived without a lookup table (bus 0 = AHB, 1 = APB1, 2 = APB2).   */
typedef enum {
    /* AHB (SYSCTRL_AHBEN) */
    CW_PERIPH_DMA      = 0x00, CW_PERIPH_FLASH = 0x01, CW_PERIPH_CRC   = 0x02,
    CW_PERIPH_EAU      = 0x03, CW_PERIPH_GPIOA = 0x04, CW_PERIPH_GPIOB = 0x05,
    CW_PERIPH_GPIOC    = 0x06, CW_PERIPH_GPIOF = 0x07, CW_PERIPH_CORDIC = 0x08,
    /* APB1 (SYSCTRL_APBEN1) */
    CW_PERIPH_ADC      = 0x20, CW_PERIPH_VC    = 0x21, CW_PERIPH_SPI1  = 0x22,
    CW_PERIPH_UART1    = 0x23, CW_PERIPH_UART2  = 0x24, CW_PERIPH_ATIM  = 0x25,
    CW_PERIPH_GTIM1    = 0x26, CW_PERIPH_GTIM2  = 0x27, CW_PERIPH_UART3 = 0x28,
    CW_PERIPH_GTIM3    = 0x2B, CW_PERIPH_GTIM4  = 0x2C, CW_PERIPH_SPI2  = 0x2D,
    CW_PERIPH_SPI3     = 0x2E,
    /* APB2 (SYSCTRL_APBEN2) */
    CW_PERIPH_RTC      = 0x41, CW_PERIPH_BTIM123 = 0x42, CW_PERIPH_IWDT = 0x44,
    CW_PERIPH_WWDT     = 0x45, CW_PERIPH_I2C1   = 0x46, CW_PERIPH_LPTIM = 0x47,
    CW_PERIPH_OPA      = 0x49, CW_PERIPH_DAC    = 0x4A, CW_PERIPH_I2C2  = 0x4B,
    CW_PERIPH_HALLTIM  = 0x4C,
    CW_PERIPH_COUNT
} ClockPeriph;

/* Prescaler families of the timer units (timerConfig()) */
typedef enum {
    CW_TIMER_DIV_ANY = 0,   /* 16-bit prescaler, any ratio 1..65536 (GTIMx, ATIM, BTIM) */
    CW_TIMER_DIV_POW2,      /* 1,2,4,...,128                                (LPTIM)     */
    CW_TIMER_DIV_HALL       /* 1,2,4,8                                      (HALLTIM)   */
} TimerDividerSet;

typedef struct {
    uint32_t hsiOscHz;    /* effective HSIOSC frequency (96 MHz nominal)       */
    uint32_t hsiDiv;      /* HSI divider: 1..10, 12, 16, 20, 24, 28, 32       */
    uint32_t hseHz;       /* HSE crystal / clock frequency, 0 = HSE not used   */
    SysclkSource sysclk;  /* SYSCLK source                                    */
    uint32_t hclkDiv;     /* 1,2,4,...,128                                    */
    uint32_t pclkDiv;     /* 1,2,4,8                                          */
} ClockConfig;

/* Prescaler + period for a timer channel.  PSC = prescaler - 1,
   ARR = period - 1.  errorPpm = (actual - target) / target * 1e6. */
typedef struct {
    uint32_t prescaler;
    uint32_t period;
    uint32_t actualHz;
    int32_t  errorPpm;
} TimerConfig;

/* UART 16x oversampling: baud = UCLK / (16 * brrInt + brrFrac) */
typedef struct {
    uint16_t brrInt;
    uint16_t brrFrac;
    uint32_t actualBaud;
    int32_t  errorPpm;
} UartConfig;

/* SPI master: SCK = PCLK / (2 * (prescalerCode + 1)) */
typedef struct {
    uint32_t prescalerCode;   /* value for SPI_InitTypeDef::SPI_BaudRatePrescaler */
    uint32_t actualHz;
} SpiConfig;

/* ADC: ADCCLK = PCLK / clkDivRatio */
typedef struct {
    uint32_t clkDiv;          /* ADC_Clk_Div1 / _Div2 / _Div4 / _Div8 */
    uint32_t adcClkHz;
} AdcConfig;

/* ---------------------------------------------------------------------- */
/* C API (used by the core's .c files)                                      */
/* ---------------------------------------------------------------------- */
#ifdef __cplusplus
extern "C" {
#endif

/* HCLK / PCLK in Hz — the authoritative values of the running clock tree. */
uint32_t    cw_clock_hclk_hz(void);
uint32_t    cw_clock_pclk_hz(void);

/* Apply the menu-selected boot configuration (ClockManager.cpp keeps the
   F_CPU plan). */
void        cw_clock_begin(void);

/* Publish an RC-trim result for HSIOSC (clock_cal.cpp): re-derives every
   derived frequency, the flash wait state and the SysTick time base. */
void        cw_clock_set_hsi_osc_hz(uint32_t hz);

void        cw_clock_periph_enable(ClockPeriph p);
void        cw_clock_periph_disable(ClockPeriph p);
void        cw_clock_periph_reset(ClockPeriph p);

TimerConfig cw_clock_timer_config(uint32_t targetHz, TimerDividerSet set);
AdcConfig   cw_clock_adc_config(uint32_t maxAdcClkHz);

/* HCLK cycle <-> microsecond conversion, kept current by the clock object
   so micros() / delayMicroseconds() stay right for any HCLK:
     - cw_cycles_per_us      : integer HCLK cycles per microsecond when the
                               clock is a whole number of MHz (0 otherwise)
     - cw_us_per_cycle_q16   : 65536 * microseconds per HCLK cycle, only
       used (and approximate to < 0.1 %) when cw_cycles_per_us is 0
     - cw_cycles_per_us_q16  : 65536 * HCLK cycles per microsecond        */
extern volatile uint32_t cw_cycles_per_us;
extern volatile uint32_t cw_us_per_cycle_q16;
extern volatile uint32_t cw_cycles_per_us_q16;

#ifdef __cplusplus
}
#endif

/* ---------------------------------------------------------------------- */
/* C++ class                                                               */
/* ---------------------------------------------------------------------- */
#ifdef __cplusplus

class ClockManagerClass {
public:
    ClockManagerClass();

    /* Apply the menu-selected configuration at boot (called from init()). */
    void begin();

    /* Reconfigure the clock tree at run time following the UM 4.5 switching
       flow (flash wait states raised before, lowered after the change).
       Returns false and leaves the running clock untouched when the
       configuration is not realisable (bad divider, HSE not stable...).
       NOTE: peripherals already running (UART baud, timer periods...) keep
       their register values and must be re-initialised afterwards. */
    bool setConfig(const ClockConfig &cfg);

    const ClockConfig &config() const { return _cfg; }

    /* --- frequencies of the running clock tree -------------------------- */
    uint32_t hsiHz() const;        /* HSIOSC / hsiDiv                        */
    uint32_t hseHz() const;        /* 0 when HSE is off                      */
    uint32_t sysclkHz() const;     /* source actually feeding SYSCLK          */
    uint32_t hclkHz() const;       /* core / SysTick / AHB clock             */
    uint32_t pclkHz() const;       /* APB peripheral clock                   */
    uint32_t cyclesPerUsQ16() const { return cw_cycles_per_us_q16; }

    uint32_t cyclesToUs(uint32_t cycles) const;
    uint32_t usToCycles(uint32_t us) const;

    /* RC trim result of clock_cal.cpp: the HSIOSC now runs at hz. */
    void setHsiOscHz(uint32_t hz);

    /* --- HSE ----------------------------------------------------------- */
    /* Enable the HSE crystal (4..32 MHz) and remember its frequency so
       SYSCLK / peripheral math can use it.  driver = SYSCTRL_HSE_DRIVER_LEVELx. */
    bool enableHse(uint32_t hz, uint8_t driver = 5, bool fltEnable = false);
    void disableHse();
    bool hseReady() const;
    bool hseFailed() const;

    /* --- peripheral clock gating ---------------------------------------- */
    void enable(ClockPeriph p)  { cw_clock_periph_enable(p); }
    void disable(ClockPeriph p) { cw_clock_periph_disable(p); }
    void reset(ClockPeriph p)   { cw_clock_periph_reset(p); }

    /* --- divider calculators ------------------------------------------- */
    /* Best (prescaler, period) so that PCLK / prescaler / period ~= targetHz.
       Ties in error go to the larger period (more duty resolution). */
    TimerConfig timerConfig(uint32_t targetHz,
                            TimerDividerSet set = CW_TIMER_DIV_ANY,
                            uint32_t maxPeriod = 65536u) const;

    /* BRRI / BRRF for a UART clocked from PCLK, 16x oversampling. */
    UartConfig uartConfig(uint32_t baud) const;

    /* Prescaler for a master SCK that never exceeds sckHz (nor maxHz). */
    SpiConfig spiConfig(uint32_t sckHz, uint32_t maxHz = 24000000u) const;

    /* Smallest ADC clock divider that keeps ADCCLK <= maxAdcClkHz. */
    AdcConfig adcConfig(uint32_t maxAdcClkHz) const;

private:
    /* re-derive HCLK / PCLK, SystemCoreClock, the cycle constants and SysTick */
    void publish(uint32_t hclk, uint32_t pclk);

    ClockConfig _cfg;
    uint32_t    _hclk;   /* running HCLK in Hz */
    uint32_t    _pclk;   /* running PCLK in Hz */
};

extern ClockManagerClass Clock;

#endif /* __cplusplus */
