/*
  main.cpp — Arduino main entry for CW32L012x8
*/

#include "Arduino.h"

void serialEvent(void) __attribute__((weak));

/* Firmware identity, read back over SWD by the test rig (extras/HANDOFF.md
   §3.3).  A build script passes a fresh -DCW_FW_STAMP=0x... per compile;
   main() writes the value into RAM before anything else, so seeing the
   expected number at &cw_fw_stamp proves that *this* image is executing —
   "verify OK" only proves what is in flash, not what runs.
   Without the define the store is not compiled and the unreferenced
   variable is garbage-collected: no flash or RAM cost for IDE builds. */
#ifndef CW_FW_STAMP
#define CW_FW_STAMP 0u
#endif
volatile uint32_t cw_fw_stamp;

int main(void)
{
#if (CW_FW_STAMP != 0u)
    cw_fw_stamp = (uint32_t)CW_FW_STAMP;
#endif
    init();          /* clocks / SysTick / RTC source (see wiring.cpp) */
    initVariant();   /* weak, variant may override */

    /* printf()/scanf() reach Serial immediately: picolibc's stdio streams
       are unbuffered by default (one write()/read() per character), so no
       setvbuf() here — calling it would link picolibc's bufio + malloc
       machinery (~1.4 KB) into every sketch. */

    setup();

    for (;;) {
        loop();
        if (arduino::serialEventRun) {
            arduino::serialEventRun();
        }
    }
    return 0;
}
