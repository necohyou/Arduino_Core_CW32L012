/*
  WMath.cpp — random() / randomSeed() (map/makeWord come from api/Common.cpp)
*/

#include "Arduino.h"
#include <stdlib.h>

void randomSeed(unsigned long seed)
{
    if (seed != 0UL) {
        srand((unsigned int)seed);
    }
}

long random(long howbig)
{
    if (howbig <= 0) {
        return 0;
    }
    return (long)(rand() % howbig);
}

long random(long howsmall, long howbig)
{
    if (howsmall >= howbig) {
        return howsmall;
    }
    return random(howbig - howsmall) + howsmall;
}
