/*
  serial_stdio.cpp — picolibc stdio (printf / scanf) over the Serial backend.

  The output/input lands on the Serial backend selected by the "Serial Backend"
  menu (on-chip UART3 by default, SEGGER RTT when selected).

  The three standard streams are defined here on purpose.  picolibc itself
  only declares them; they come from the "os library", and the dummy host
  library this core links against supplies a stdout whose put function
  discards every character -- and no stdin at all.  So without these
  definitions printf() output would never reach Serial and scanf() would not
  even link.  Each stream is unbuffered: one Serial call per character, so
  printf() appears immediately and scanf() does not swallow input ahead of
  the format string.

  - stdout / stderr : write, always provided, printf() goes to Serial (or is
                      discarded when no Serial backend is enabled at all).
  - stdin           : "Printf + Scanf" (ARDUINO_SCANF) reads from Serial;
                      "Printf only" builds still provide an stdin that
                      reports EOF, so scanf() links but never gets input.
*/

#include "Arduino.h"
#include <stdio.h>

/* Serial exists when the backend is RTT, or at least UART3 is switched on
   in the "UART3 (Serial)" menu.  With neither, printf() still links but its
   output is discarded, and stdin reports EOF. */
#if defined(ARDUINO_SERIAL_BACKEND_RTT) || CW_HAS_UART3
#define CW_SERIAL_PRESENT 1
#else
#define CW_SERIAL_PRESENT 0
#endif

static int cw_stdout_putc(char c, FILE *stream)
{
    (void)stream;
#if CW_SERIAL_PRESENT
    Serial.write((uint8_t)c);
#endif
    return (int)(uint8_t)c;
}

#if defined(ARDUINO_SCANF) && CW_SERIAL_PRESENT
static int cw_stdin_getc(FILE *stream)
{
    (void)stream;
    int c;
    do {
        c = Serial.read();               /* block until a byte arrives */
    } while (c < 0);
    return c;
}
#else
/* "Printf only": stdin exists so scanf() still links, but it never receives
   anything -- every read reports end-of-file (scanf returns EOF). */
static int cw_stdin_eof(FILE *stream)
{
    (void)stream;
    return EOF;
}
#endif

extern "C" {

static FILE __cw_stdout = FDEV_SETUP_STREAM(cw_stdout_putc, NULL, NULL, _FDEV_SETUP_WRITE);
FILE * const stdout = &__cw_stdout;
FILE * const stderr = &__cw_stdout;

#if defined(ARDUINO_SCANF) && CW_SERIAL_PRESENT
static FILE __cw_stdin = FDEV_SETUP_STREAM(NULL, cw_stdin_getc, NULL, _FDEV_SETUP_READ);
#else
static FILE __cw_stdin = FDEV_SETUP_STREAM(NULL, cw_stdin_eof, NULL, _FDEV_SETUP_READ);
#endif
FILE * const stdin = &__cw_stdin;

/* POSIX entry points, for code that prefers read()/write() over stdio. */
ssize_t write(int fd, const void *buf, size_t count)
{
    (void)fd;
#if CW_SERIAL_PRESENT
    const uint8_t *p = (const uint8_t *)buf;
    for (size_t i = 0; i < count; i++) {
        Serial.write(p[i]);
    }
#endif
    return (ssize_t)count;
}

#if defined(ARDUINO_SCANF) && CW_SERIAL_PRESENT
ssize_t read(int fd, void *buf, size_t count)
{
    (void)fd;
    uint8_t *p = (uint8_t *)buf;
    size_t n = 0;
    int c;
    if (count == 0) { return 0; }
    do {
        c = Serial.read();
    } while (c < 0);
    p[n++] = (uint8_t)c;
    while (n < count) {
        c = Serial.read();
        if (c < 0) { break; }
        p[n++] = (uint8_t)c;
    }
    return (ssize_t)n;
}
#endif

} /* extern "C" */
