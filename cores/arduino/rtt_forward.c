/*
  rtt_forward.c — include the official SEGGER RTT sources
  (tools/SEGGER.RTT/8.58.0/RTT/SEGGER_RTT.c) into the core build, but only
  when the "Serial Backend = Segger RTT" menu option is active.  Arduino
  compiles every .c under cores/, so a plain guard keeps RTT out of UART
  builds without touching the official files.
*/

#if defined(ARDUINO_SERIAL_BACKEND_RTT)
#include "SEGGER_RTT.c"
#endif
