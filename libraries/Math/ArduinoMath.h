/*
  ArduinoMath.h — Arduino Math 函数面（CW32L012x8 / WHXY）

  把 Arduino 常用数学函数全部落到片上硬件：
  - 三角/双曲/反函数  ->  CORDIC 协处理器
  - exp/log/pow       ->  CORDIC 组合（sinh+cosh = e^x；pow = e^(y·ln x)）
  - sqrt/hypot        ->  CORDIC
  - 整数 map()/除法   ->  EAU 硬件（core 的 map() 里所有整数除法自动走 EAU）

  相对误差 1e-6~3e-4（普通函数 ~1e-5，exp/pow 组合运算放大至 ~3e-4）；
  速度为 libm 软浮点的 1.2~3.3 倍。角度为弧度。用法：

      #include <ArduinoMath.h>
      float s = Math.sin(1.0472f);      // 0.8660
      float v = Math.pow(2.0f, 10.0f);  // 1024
      long  r = map(512, 0, 1023, 0, 255);  // core 提供，除法走 EAU

  说明：
  - 头文件名为 ArduinoMath.h 而非 Math.h：Windows 不区分大小写，Math.h 会
    遮蔽 libm 的 <math.h>（同 core 里 api/String.h 遮蔽 string.h 的老坑）；
  - 全部为 float 进 float 出；与 math.h 的 double 版同名函数互不冲突
    （Math.xxx 是对象方法，不占用全局名）；
  - 需要双精度语义时请显式用 math.h 的 double 版；
  - Math 与 CORDIC 共享同一个全局协处理器，接口对中断安全（PRIMASK 临界区）。
*/

#pragma once

#include <Arduino.h>
#include <CORDIC.h>

class MathClass {
public:
    /* 三角（弧度） */
    float sin(float x);
    float cos(float x);
    float tan(float x);
    float asin(float x);                /* [-1,1] -> [-π/2,π/2] */
    float acos(float x);                /* [-1,1] -> [0,π] */
    float atan(float x);
    float atan2(float y, float x);

    /* 双曲 */
    float sinh(float x);
    float cosh(float x);
    float tanh(float x);
    float atanh(float x);               /* |x| < 1 */

    /* 指数与对数 */
    float exp(float x);                 /* e^x */
    float log(float x);                 /* 自然对数 ln，x > 0 */
    float log10(float x);               /* x > 0 */
    float pow(float x, float y);        /* x>0 全支持；x<0 仅整数 y；x==0 按 IEEE */

    /* 根与模长 */
    float sqrt(float x);                /* x >= 0 */
    float hypot(float x, float y);      /* sqrt(x²+y²) */
};

extern MathClass Math;
