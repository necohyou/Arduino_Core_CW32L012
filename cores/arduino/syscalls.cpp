/*
  syscalls.cpp — bare-metal support for picolibc on the CW32L012 core.

  picolibc talks to the board through POSIX-style names (no leading
  underscore): write/read/sbrk/isatty/fstat/_exit.  The weak stubs in
  libdummyhost.a cover everything a sketch never uses; this file provides
  the ones that must behave properly:
    - isatty()/fstat(): tell picolibc that stdout is a character device so
      printf() is line-buffered (flushes on '\n').
    - _exit(): endless loop after main() returns / exit().
  write() lives in serial_stdio.cpp (printf -> Serial), read() too when the
  "Printf + Scanf" menu is selected.  sbrk() is picolibc's own weak one and
  uses __heap_start/__heap_end from the linker script.
*/

#include <sys/stat.h>
#include <unistd.h>
#include <stddef.h>
#include <stdint.h>

/* C linkage: these names are called from the C parts (SPL asserts) and
   referenced by picolibc. */
extern "C" {

/* SPL (base_types.h) assert hook — required whenever USE_FULL_ASSERT is on. */
void assert_failed(uint8_t *file, uint32_t line)
{
    (void)file;
    (void)line;
    for (;;) {
        /* trap: a driver parameter check failed; attach a debugger to inspect */
    }
}

int isatty(int fd)
{
    (void)fd;
    return 1;
}

int fstat(int fd, struct stat *st)
{
    (void)fd;
    st->st_mode = S_IFCHR;
    return 0;
}

void _exit(int code) __attribute__((noreturn));
void _exit(int code)
{
    (void)code;
    for (;;) {
    }
}

} /* extern "C" */
