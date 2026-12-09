/*
  RTTClass.h — Arduino HardwareSerial backed by the official SEGGER RTT
  (channel 0 "Terminal"), package tools/SEGGER.RTT/8.58.0.

  Selected by the "Serial Backend = Segger RTT" core menu option, which
  defines ARDUINO_SERIAL_BACKEND_RTT.  When that option is not selected this
  whole file compiles to nothing and no RTT code enters the firmware.

  Output: Serial.print*() -> SEGGER_RTT_Write(0)
  Input : Serial.read()/available() <- SEGGER_RTT_Read(0) (bytes typed into
          the host side: J-Link RTT Viewer, OpenOCD "rtt" server, ...)
*/

#pragma once

#if defined(ARDUINO_SERIAL_BACKEND_RTT)

#include "api/HardwareSerial.h"

class RTTClass : public arduino::HardwareSerial
{
public:
    RTTClass();

    void begin(unsigned long baudrate) override;
    void begin(unsigned long baudrate, uint16_t config) override;
    void end() override;
    int available(void) override;
    int peek(void) override;
    int read(void) override;
    void flush(void) override;
    size_t write(uint8_t c) override;
    size_t write(const uint8_t *buffer, size_t size) override;
    int availableForWrite(void) override;
    using arduino::Print::write;
    operator bool() override;

private:
    bool _begun;
    bool _peeked;
    int  _peek;
};

extern RTTClass Serial;

#endif /* ARDUINO_SERIAL_BACKEND_RTT */
