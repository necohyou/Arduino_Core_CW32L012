/*
  stdio_variant.cpp — pick the picolibc printf / scanf implementation.

  picolibc contains several implementations of the printf and of the scanf
  family; three are selectable through the IDE menu:

      __i_vfprintf / __i_vfscanf   integer only (smallest)
      __l_vfprintf / __l_vfscanf   long long, no floating point
      __d_vfprintf / __d_vfscanf   double      (full C, the library default)

  (A fourth, "float only", variant is not offered: it wants float arguments
  passed as raw bit patterns via printf_float(), so a plain printf("%f", f)
  silently prints wrong values.)

  Every member of both families (printf, fprintf, sprintf, snprintf, vprintf,
  scanf, fscanf, sscanf, ...) ends up in vfprintf / vfscanf, and picolibc's
  own copies of those two entry points are hard-wired to the "d" versions.

  The IDE menu "printf/scanf float support" (boards.txt: menu.iolvl) selects
  the implementation by defining CW_PRINTF_IMPL / CW_SCANF_IMPL.  This file
  then provides vfprintf / vfscanf itself as tiny tail calls to the chosen
  implementation, which also stops the linker from ever pulling picolibc's
  double-capable copies.

  Why not "-Wl,--defsym vfprintf=__i_vfprintf" (what GCC's --printf= driver
  option does)?  LLD turns a --defsym into a reference, and --gc-sections
  then keeps the whole printf/scanf code alive even in sketches that never
  call printf.  A real wrapper function is only kept when it is referenced.
*/

#include <stdio.h>
#include <stdarg.h>

/* picolibc (C) references these names: keep C linkage. */
extern "C" {

#ifdef CW_PRINTF_IMPL
int vfprintf(FILE *stream, const char *fmt, va_list ap)
{
    return CW_PRINTF_IMPL(stream, fmt, ap);
}
#endif

#ifdef CW_SCANF_IMPL
int vfscanf(FILE *stream, const char *fmt, va_list ap)
{
    return CW_SCANF_IMPL(stream, fmt, ap);
}
#endif

} /* extern "C" */
