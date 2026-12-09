/*
  AnalogWriteMega  (CW32L012x8 适配版)

  原版示例在 Arduino Mega 上依次对 2..13 号脚做 analogWrite() 渐亮渐灭，
  因为 Mega 每个脚都有硬件 PWM。CW32L012x8 只有三路硬件 PWM：
      PA10  (LPTIM_OUT,   AF5)
      PB00  (HALLTIM_OUT, AF9)
      PB03  (GTIM3_CH2,   AF8)
  其余引脚调用 analogWrite() 会退化成“>=50% 输出高电平”的开关，无法演示渐变，
  所以这里改成依次对这三个 PWM 脚做 0..255 渐亮渐灭。

  接线：三个 LED（各串 220Ω）分别接 PA10 / PB00 / PB03 到地。
  串口：Serial = UART3，TX = PF07 / RX = PF06，115200bps（本示例不打印）。

  created 8 Feb 2009 by Tom Igoe（原版）
  本适配版属公共领域。
*/

const int pwmPins[] = { PA10, PB00, PB03 };
const int pwmCount  = (int)(sizeof(pwmPins) / sizeof(pwmPins[0]));

void setup() {
  for (int i = 0; i < pwmCount; i++) {
    pinMode(pwmPins[i], OUTPUT);
  }
}

void loop() {
  for (int i = 0; i < pwmCount; i++) {
    int p = pwmPins[i];
    for (int brightness = 0; brightness < 255; brightness++) {
      analogWrite(p, brightness);
      delay(2);
    }
    for (int brightness = 255; brightness >= 0; brightness--) {
      analogWrite(p, brightness);
      delay(2);
    }
    delay(100);
  }
}
