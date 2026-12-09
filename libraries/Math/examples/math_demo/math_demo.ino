/*
  math_demo — Arduino Math 硬件加速演示（CW32L012x8 / WHXY）

  Math.xxx 全部走片上 CORDIC 协处理器；map()/整数除法走 EAU 硬件。
  接线：Serial = UART3，TX = PF07 / RX = PF06，115200bps。
*/

#include <ArduinoMath.h>

void setup() {
  Serial.begin(115200);
  while (!Serial) { }

  Serial.println("== CW32L012 Math (CORDIC + EAU) ==");

  Serial.print("sin(30deg)  = "); Serial.println(Math.sin(0.5235988f), 6);   // 0.500000
  Serial.print("cos(30deg)  = "); Serial.println(Math.cos(0.5235988f), 6);   // 0.866025
  Serial.print("tan(45deg)  = "); Serial.println(Math.tan(0.7853982f), 6);   // 1.000000
  Serial.print("asin(0.5)   = "); Serial.println(Math.asin(0.5f), 6);        // 0.523599
  Serial.print("acos(0.5)   = "); Serial.println(Math.acos(0.5f), 6);        // 1.047198
  Serial.print("atan2(1,2)  = "); Serial.println(Math.atan2(1.0f, 2.0f), 6); // 0.463648

  Serial.print("sinh(1)     = "); Serial.println(Math.sinh(1.0f), 6);        // 1.175201
  Serial.print("cosh(1)     = "); Serial.println(Math.cosh(1.0f), 6);        // 1.543081
  Serial.print("tanh(1)     = "); Serial.println(Math.tanh(1.0f), 6);        // 0.761594
  Serial.print("atanh(0.5)  = "); Serial.println(Math.atanh(0.5f), 6);       // 0.549306

  Serial.print("exp(1)      = "); Serial.println(Math.exp(1.0f), 6);         // 2.718282
  Serial.print("log(2)      = "); Serial.println(Math.log(2.0f), 6);         // 0.693147
  Serial.print("log10(100)  = "); Serial.println(Math.log10(100.0f), 6);     // 2.000000
  Serial.print("pow(2,10)   = "); Serial.println(Math.pow(2.0f, 10.0f), 6);  // 1024
  Serial.print("pow(-2,3)   = "); Serial.println(Math.pow(-2.0f, 3.0f), 6);  // -8

  Serial.print("sqrt(2)     = "); Serial.println(Math.sqrt(2.0f), 6);        // 1.414214
  Serial.print("hypot(3,4)  = "); Serial.println(Math.hypot(3.0f, 4.0f), 6); // 5.000000

  /* map() 的整数除法由 EAU 硬件执行 */
  Serial.print("map(512)    = "); Serial.println(map(512, 0, 1023, 0, 255)); // 127
}

void loop() {
}
