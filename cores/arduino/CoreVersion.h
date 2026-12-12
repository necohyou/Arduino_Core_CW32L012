/*
  CoreVersion.h — which build of the WHXY CW32L012 core this is.

  CW_CORE_VERSION is a plain string so a sketch can print it:
      Serial.println(CW_CORE_VERSION);

  Releases:
    0.0.1  pure-register core; SPL sources stay available behind the
           "SPL Drivers" menu but are not built by default
    0.0.2  SSD1327 4 bpp display driver with the EGFX drawing layer,
           transmit-only SPI bursts and DMA, fast pin I/O macros, flash
           prefetch and cache at high clock, and .bin images that run their
           global constructors
*/

#pragma once

#define CW_CORE_VERSION      "0.0.2"
#define CW_CORE_IMPL_SPL     1
#define CW_CORE_IMPL_REG     2
#define CW_CORE_IMPL         CW_CORE_IMPL_REG
