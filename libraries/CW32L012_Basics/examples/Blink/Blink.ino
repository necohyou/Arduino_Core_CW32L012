/*
  Blink — Arduino IDE 自带 Basic 示例（CW32L012 适配版）

  点亮板载 LED 一秒、熄灭一秒，循环往复。
  适配说明：CW32L012x8 无板载 LED 时 LED_BUILTIN 指向 PC13（variant 定义），
  可把 LED 接到 PC13，或改用任意 GPIO（如 PA0..PA12）。

  源：https://docs.arduino.cc/built-in-examples/basics/Blink/
  （本文件为官方示例的 CW32L012 移植版，注释按板卡差异微调）
*/

// 上电/复位后 setup 只运行一次：
void setup() {
  // 把 LED_BUILTIN 配置为数字输出：
  pinMode(LED_BUILTIN, OUTPUT);
}

// loop 永远循环执行：
void loop() {
  digitalWrite(LED_BUILTIN, HIGH);  // 输出高电平，点亮 LED
  delay(1000);                      // 等 1 秒
  digitalWrite(LED_BUILTIN, LOW);   // 输出低电平，熄灭 LED
  delay(1000);                      // 等 1 秒
}
