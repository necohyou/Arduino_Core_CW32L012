/*
  Temperature.h - internal temperature sensor of the CW32L012x8.

  The sensor is ADC channel 14 and must be switched on through the BGR
  block; the two calibration bytes sit in the factory info row
  (0x1007CD / 0x1007CE) and are used exactly the way the SPL does.
*/
#pragma once

#include <Arduino.h>

class TemperatureClass {
public:
    void begin(float vdda = 3.3f);        /* switches the sensor on */
    void end();                          /* switches it off again */

    uint16_t raw(uint8_t samples = 4);    /* channel 14, averaged */
    float readCelsius(uint8_t samples = 4);
    float readFahrenheit(uint8_t samples = 4);

    /* channel 15 is the fixed 1.2 V reference, good for checking VDDA */
    float readVdda(uint8_t samples = 4);

    void  setVdda(float v) { _vdda = v; }
    float getVdda() const  { return _vdda; }

private:
    float _vdda = 3.3f;
};

extern TemperatureClass Temperature;
