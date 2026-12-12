// Print.h — flat include for libraries written against the classic Arduino
// layout.  The ArduinoCore-API implementation lives in api/, and sketch code
// has always been able to write `#include <Print.h>` (U8g2, Adafruit_GFX and
// friends do), so forward it here instead of forcing an api/ prefix.
#pragma once
#include "api/Print.h"
