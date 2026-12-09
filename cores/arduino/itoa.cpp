/*
  itoa.cpp — itoa / ltoa / utoa / ultoa (declared in api/itoa.h)
*/

#include <stddef.h>
#include "api/itoa.h"

static void cw_reverse(char *s, int len)
{
    int i, j;
    char t;
    for (i = 0, j = len - 1; i < j; i++, j--) {
        t = s[i];
        s[i] = s[j];
        s[j] = t;
    }
}

static char *cw_ultoa_raw(unsigned long value, char *string, int radix)
{
    int i = 0;
    const char digits[] = "0123456789abcdefghijklmnopqrstuvwxyz";

    if (radix < 2 || radix > 36) {
        radix = 10;
    }
    if (value == 0UL) {
        string[i++] = '0';
    }
    while (value > 0UL) {
        string[i++] = digits[value % (unsigned)radix];
        value /= (unsigned)radix;
    }
    string[i] = '\0';
    cw_reverse(string, i);
    return string;
}

char *ultoa(unsigned long value, char *string, int radix)
{
    return cw_ultoa_raw(value, string, radix);
}

char *utoa(unsigned value, char *string, int radix)
{
    return cw_ultoa_raw((unsigned long)value, string, radix);
}

char *ltoa(long value, char *string, int radix)
{
    unsigned long v;
    int i = 0;

    if (radix == 10 && value < 0) {
        string[i++] = '-';
        v = (unsigned long)(-(value + 1)) + 1UL;   /* safe for LONG_MIN */
    } else {
        v = (unsigned long)value;
    }
    cw_ultoa_raw(v, string + i, radix);
    return string;
}

char *itoa(int value, char *string, int radix)
{
    return ltoa((long)value, string, radix);
}
