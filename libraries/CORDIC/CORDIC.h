/*
  CORDIC.h — CW32L012x8 硬件 CORDIC 协处理器 (WHXY)

  芯片自带 CORDIC 协处理器，硬件快速计算三角/双曲/对数/开方函数。
  实测比 libm 软浮点版快 1.5~3.5 倍（24 MHz：sin 2.5×、ln 3.6×、sqrt 1.4×）；
  Q1.31 定点、32 次迭代，结果相对误差约 1e-5 ~ 1e-6。

  用法：
      #include <CORDIC.h>
      float s = CORDIC.sin(1.0472f);        // 弧度，sin(60°)=0.8660
      float a = CORDIC.atan2(1.0f, 1.0f);   // = 0.7854 (π/4)
      float r = CORDIC.sqrt(2.0f);          // = 1.4142

  说明：
  - 全部接口为 float 进 float 出，角度为弧度；
  - 内部走 Q1.31 定点硬件，结果相对误差约 1e-6，不适合需要双精度语义的场合；
  - CORDIC 为全局唯一单元，接口对中断安全（PRIMASK 临界区）。
*/

#pragma once

#include <Arduino.h>

class CORDICClass {
public:
    /* 三角函数（弧度） */
    float sin(float rad);
    float cos(float rad);
    /* 一次硬件运算同时得 sin 与 cos（省一半时间） */
    void  sinCos(float rad, float &s, float &c);
    float atan2(float y, float x);      /* 弧度，值域 (-π, π] */
    float atan(float x);                /* 弧度，值域 (-π/2, π/2) */

    /* 双曲函数 */
    void  sinhCosh(float x, float &s, float &c);  /* 一次硬件运算同时得 sinh 与 cosh */
    float sinh(float x);
    float cosh(float x);                /* |x| ≤ 1 为硬件直算域，更大值倍角递推 */
    float atanh(float x);               /* |x| < 1（经 ln 组合，全量程） */

    /* 对数与开方 */
    float ln(float x);                  /* x > 0 */
    float sqrt(float x);                /* x >= 0 */
    float hypot(float x, float y);      /* sqrt(x²+y²) */
};

extern CORDICClass CORDIC;
