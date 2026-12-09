/*
  cordic_math — CORDIC 硬件数学函数演示（CW32L012x8 / WHXY）

  芯片自带 CORDIC 协处理器，三角/双曲/对数/开方全部走硬件，
  比 libm 软浮点实现快一个数量级以上，相对误差约 1e-5。

  接线：Serial = UART3，TX = PF07 / RX = PF06，115200bps。
*/

#include <CORDIC.h>

void setup() {
  Serial.begin(115200);
  while (!Serial) { }

  Serial.println("== CW32L012 CORDIC ==");

  /* 一次硬件运算同时得 sin 与 cos */
  float s, c;
  CORDIC.sinCos(0.5235988f, s, c);                 // 30° = 0.5236 rad
  Serial.print("sin(30 deg) = "); Serial.println(s, 6);   // 0.500000
  Serial.print("cos(30 deg) = "); Serial.println(c, 6);   // 0.866025

  Serial.print("atan2(1,1)  = "); Serial.println(CORDIC.atan2(1.0f, 1.0f), 6);   // 0.785398 (pi/4)
  Serial.print("atan(1)     = "); Serial.println(CORDIC.atan(1.0f), 6);          // 0.785398
  Serial.print("sqrt(2)     = "); Serial.println(CORDIC.sqrt(2.0f), 6);          // 1.414214
  Serial.print("ln(2)       = "); Serial.println(CORDIC.ln(2.0f), 6);            // 0.693147
  Serial.print("hypot(3,4)  = "); Serial.println(CORDIC.hypot(3.0f, 4.0f), 6);   // 5.000000

  /* 双曲函数一次硬件运算同时得 sinh 与 cosh */
  float sh, ch;
  CORDIC.sinhCosh(1.0f, sh, ch);
  Serial.print("sinh(1)     = "); Serial.println(sh, 6);   // 1.175201
  Serial.print("cosh(1)     = "); Serial.println(ch, 6);   // 1.543081

  Serial.print("atanh(0.5)  = "); Serial.println(CORDIC.atanh(0.5f), 6);         // 0.549306
}

void loop() {
}
