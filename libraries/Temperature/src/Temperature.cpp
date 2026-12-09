#include "Temperature.h"
#include "wiring_private.h"
#include "cw32l012_adc.h"

TemperatureClass Temperature;

/* factory trim block */
#define TS_T0_ADDR   0x001007CDu
#define TS_TRIM_ADDR 0x001007CEu
#define TS_COEFF     0.095765f
#ifndef CW_ADC_CLK_MAX_HZ
#define CW_ADC_CLK_MAX_HZ 3000000UL
#endif

static uint16_t adc_once(uint32_t ch) {
    ADC_TypeDef *a = CW_ADC1;
    AdcConfig ac = cw_clock_adc_config(CW_ADC_CLK_MAX_HZ);
    cw_clock_periph_enable(CW_PERIPH_ADC);

    a->CR = (a->CR & ~(ADC_CR_ENS_Msk | ADC_CR_CLK_Msk |
                       ADC_CR_CONT_Msk | ADC_CR_SLAVE_Msk)) | ac.clkDiv;
    a->SQRCFR = ch;
    a->SAMPLE = 0x0Fu;
    a->CR_f.EN = 1u;

    a->START = ADC_START_START_Msk;
    for (uint32_t guard = 0; guard < 4800000UL; guard++) {
        if ((a->ISR & ADC_ISR_EOC_Msk) != 0u) break;
    }
    a->ICR = 0x0000u;
    return (uint16_t)a->RESULT0;
}

static uint16_t adc_avg(uint32_t ch, uint8_t n) {
    if (n == 0) n = 1;
    uint32_t sum = 0;
    for (uint8_t i = 0; i < n; i++) sum += adc_once(ch);
    return (uint16_t)(sum / n);
}

void TemperatureClass::begin(float vdda) {
    _vdda = vdda;
    /*
      The BGR write only sticks once the ADC block is up and running —
      writing it first leaves CR at 0 and channel 14 reads zero (measured).
      So do one throw-away conversion, then switch the sensor on.
    */
    (void)adc_once(ADC_InputVref1P2);
    CW_BGR->CR_f.BGREN = 1u;             /* bandgap first ... */
    CW_BGR->CR_f.TSEN  = 1u;             /* ... then the sensor branch */
    delayMicroseconds(200);              /* let the sensor settle */
}

void TemperatureClass::end() {
    CW_BGR->CR_f.TSEN = 0u;
}

uint16_t TemperatureClass::raw(uint8_t samples) {
    return adc_avg(ADC_InputTs, samples);          /* channel 14 */
}

float TemperatureClass::readCelsius(uint8_t samples) {
    uint16_t code  = raw(samples);
    uint8_t  t0    = (uint8_t)(*(volatile uint8_t *)TS_T0_ADDR);
    uint16_t trim  = *(volatile uint16_t *)TS_TRIM_ADDR;

    return (float)(t0 >> 1) +
           TS_COEFF * (_vdda * (float)code - (float)trim * 4.095f);
}

float TemperatureClass::readFahrenheit(uint8_t samples) {
    return readCelsius(samples) * 1.8f + 32.0f;
}

float TemperatureClass::readVdda(uint8_t samples) {
    uint16_t code = adc_avg(ADC_InputVref1P2, samples);   /* channel 15 */
    if (code == 0) return 0.0f;
    return 1.2f * 4095.0f / (float)code;
}
