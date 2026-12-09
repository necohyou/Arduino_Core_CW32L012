/*
  RTTClass.cpp — Serial over the official SEGGER RTT library.

  The library itself (SEGGER_RTT.c) is pulled in by rtt_forward.c only when
  this backend is selected.  Buffer sizes come from platform.txt
  (-DBUFFER_SIZE_UP=512 -DBUFFER_SIZE_DOWN=64).
*/

#if defined(ARDUINO_SERIAL_BACKEND_RTT)

#include "RTTClass.h"
#include "SEGGER_RTT.h"

RTTClass::RTTClass() : _begun(false), _peeked(false), _peek(-1) {}

void RTTClass::begin(unsigned long baudrate)
{
    (void)baudrate;
    SEGGER_RTT_Init();
    _begun = true;
}

void RTTClass::begin(unsigned long baudrate, uint16_t config)
{
    (void)config;
    begin(baudrate);
}

void RTTClass::end()
{
    _begun = false;
}

int RTTClass::available(void)
{
    if (_peeked) { return 1; }
    return SEGGER_RTT_HasData(0) ? 1 : 0;
}

int RTTClass::peek(void)
{
    if (!_peeked) {
        _peek = read();
        _peeked = (_peek >= 0);
    }
    return _peek;
}

int RTTClass::read(void)
{
    if (_peeked) {
        _peeked = false;
        return _peek;
    }
    unsigned char c;
    return (SEGGER_RTT_Read(0, &c, 1) == 1) ? (int)c : -1;
}

void RTTClass::flush(void)
{
    /* the host drains the up-buffer asynchronously; nothing to do */
}

size_t RTTClass::write(uint8_t c)
{
    if (!_begun) { SEGGER_RTT_Init(); }
    return SEGGER_RTT_Write(0, &c, 1);
}

size_t RTTClass::write(const uint8_t *buffer, size_t size)
{
    if (!_begun) { SEGGER_RTT_Init(); }
    size_t done = 0;
    unsigned guard = 200000;              /* bounded wait for the host to drain */
    while (done < size) {
        unsigned space = SEGGER_RTT_GetAvailWriteSpace(0);
        if (space == 0) {
            if (guard-- == 0) { break; } /* no host attached: drop the rest */
            continue;
        }
        unsigned chunk = (unsigned)(size - done);
        if (chunk > space) { chunk = space; }
        unsigned n = SEGGER_RTT_Write(0, buffer + done, chunk);
        if (n == 0) { break; }
        done += n;
    }
    return done;
}

int RTTClass::availableForWrite(void)
{
    if (!_begun) { SEGGER_RTT_Init(); }
    return (int)SEGGER_RTT_GetAvailWriteSpace(0);
}

RTTClass::operator bool()
{
    return _begun;
}

RTTClass Serial;

#endif /* ARDUINO_SERIAL_BACKEND_RTT */
