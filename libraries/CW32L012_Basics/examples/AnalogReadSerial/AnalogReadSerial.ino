/*
  AnalogReadSerial — Arduino IDE 自带 Basic 示例（CW32L012 适配版）

  读取模拟输入脚 A0 的值并打印到串口监视器（也可用"串口绘图器"看曲线）。
  适配说明：CW32L012 的 A0 = PA0（ADC1_IN0，12 位精度，analogRead 返回 0~1023）；
  电位器中心抽头接 A0，两端接 3.3V 与 GND（本板工作电压 3.3V）。

  源：https://docs.arduino.cc/built-in-examples/basics/AnalogReadSerial/
*/

// 上电/复位后 setup 只运行一次：
void setup() {
  // 以 9600 bit/s 初始化串口：
  Serial.begin(9600);
}

// loop 永远循环执行：
void loop() {
  // 读取模拟脚 A0 的输入值：
  int sensorValue = analogRead(A0);
  // 打印读到的值：
  Serial.println(sensorValue);
  delay(1);  // 两次读取之间稍等，保证稳定
}
