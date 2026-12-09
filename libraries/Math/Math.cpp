/*
  Math.cpp — Arduino Math 函数面实现（CW32L012x8 / WHXY）

  全部委托给片上 CORDIC 协处理器（CORDIC 库），组合函数只用一次硬件运算：
  - tan  = sin/cos（sinCos 单发双出 + 一次软浮点除法）
  - asin/acos = atan2∘sqrt（两次硬件运算）
  - exp  = sinh+cosh（sinhCosh 单发双出，e^x = sinh x + cosh x）
  - pow  = exp(y·ln x)（两次硬件运算）
*/

#include "ArduinoMath.h"

float MathClass::sin(float x) {
    return CORDIC.sin(x);
}

float MathClass::cos(float x) {
    return CORDIC.cos(x);
}

float MathClass::tan(float x) {
    float s, c;
    CORDIC.sinCos(x, s, c);
    return s / c;
}

float MathClass::asin(float x) {
    if (x > 1.0f || x < -1.0f) return __builtin_nanf("");
    return CORDIC.atan2(x, CORDIC.sqrt(1.0f - x * x));
}

float MathClass::acos(float x) {
    if (x > 1.0f || x < -1.0f) return __builtin_nanf("");
    return CORDIC.atan2(CORDIC.sqrt(1.0f - x * x), x);
}

float MathClass::atan(float x) {
    return CORDIC.atan(x);
}

float MathClass::atan2(float y, float x) {
    return CORDIC.atan2(y, x);
}

float MathClass::sinh(float x) {
    return CORDIC.sinh(x);
}

float MathClass::cosh(float x) {
    return CORDIC.cosh(x);
}

float MathClass::tanh(float x) {
    if (x > 9.0f) return 1.0f;                 /* tanh(9) 与 1 差 8e-9 */
    if (x < -9.0f) return -1.0f;
    float s, c;
    CORDIC.sinhCosh(x, s, c);
    return s / c;
}

float MathClass::atanh(float x) {
    return CORDIC.atanh(x);
}

float MathClass::exp(float x) {
    if (x > 88.0f) return __builtin_inff();    /* 浮点域外 */
    if (x < -88.0f) return 0.0f;
    float s, c;
    CORDIC.sinhCosh(x, s, c);
    return s + c;
}

float MathClass::log(float x) {
    return CORDIC.ln(x);
}

float MathClass::log10(float x) {
    return CORDIC.ln(x) * 0.4342944819f;       /* 1/ln10 */
}

float MathClass::pow(float x, float y) {
    if (y == 0.0f) return 1.0f;
    if (x == 0.0f) return (y > 0.0f) ? 0.0f : __builtin_inff();
    if (x < 0.0f) {                            /* 负底数仅支持整数指数 */
        long iy = (long)y;
        if ((float)iy != y) return __builtin_nanf("");
        float r = exp((float)iy * CORDIC.ln(-x));
        return (iy & 1L) ? -r : r;
    }
    return exp(y * CORDIC.ln(x));
}

float MathClass::sqrt(float x) {
    return CORDIC.sqrt(x);
}

float MathClass::hypot(float x, float y) {
    return CORDIC.hypot(x, y);
}

MathClass Math;
