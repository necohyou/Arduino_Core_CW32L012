/*
  DigitalReadSerial — Arduino IDE 自带 Basic 示例（CW32L012 适配版）

  读取数字输入脚 2（=PA2）的电平，通过串口监视器打印。
  适配说明：CW32L012 的数字脚编号沿用 variant 映射，2 号脚 = PA2，
  可把按键接到 PA2 与 GND 之间（INPUT 模式下建议外部上拉或改用 INPUT_PULLUP）。

  源：https://docs.arduino.cc/built-in-examples/basics/DigitalReadSerial/
*/

// 2 号脚（CW32L012 上对应 PA2）接有按键，给它起个名字：
int pushButton = 2;

// 上电/复位后 setup 只运行一次：
void setup() {
  // 以 9600 bit/s 初始化串口：
  Serial.begin(9600);
  // 把按键脚配置为输入：
  pinMode(pushButton, INPUT);
}

// loop 永远循环执行：
void loop() {
  // 读取输入脚电平：
  int buttonState = digitalRead(pushButton);
  // 打印读到的状态：
  Serial.println(buttonState);
  delay(1);  // 两次读取之间稍等，保证稳定
}
