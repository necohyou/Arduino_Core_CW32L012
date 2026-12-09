/*
  Fade — Arduino IDE 自带 Basic 示例（CW32L012 适配版）

  用 analogWrite() 让 LED 渐亮渐灭。
  适配说明：CW32L012x8 的硬件 PWM 脚只有三个——
    PA10（LPTIM_OUT）、PB00（HALLTIM_OUT）、PB03（GTIM3_CH2）；
  官方示例用 9 号脚，本板 9 号脚（PA9）无硬件 PWM，故改用 PB03。
  （非 PWM 脚调用 analogWrite 会退化为 >=50% 占空输出高/低电平的开关效果。）

  源：https://docs.arduino.cc/built-in-examples/basics/Fade/
*/

int led = PB03;      // LED 接的 PWM 脚（CW32L012：PA10/PB00/PB03 三选一）
int brightness = 0;  // 当前亮度
int fadeAmount = 5;  // 每轮亮度增减步长

// 上电/复位后 setup 只运行一次：
void setup() {
  // 把 PWM 脚配置为输出：
  pinMode(led, OUTPUT);
}

// loop 永远循环执行：
void loop() {
  // 设置本轮亮度：
  analogWrite(led, brightness);

  // 为下一轮递增/递减亮度：
  brightness = brightness + fadeAmount;

  // 到达两端时反转渐变方向：
  if (brightness <= 0 || brightness >= 255) {
    fadeAmount = -fadeAmount;
  }
  // 等 30 毫秒，肉眼可观察到渐变效果
  delay(30);
}
