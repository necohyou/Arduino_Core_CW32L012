/*
  ReadAnalogVoltage — Arduino IDE 自带 Basic 示例（CW32L012 适配版）

  读取模拟输入脚 A0，换算成电压值并打印到串口监视器。
  适配说明：CW32L012 的 A0 = PA0（ADC1_IN0）；analogRead 默认 10 位（0~1023）；
  本板工作电压 3.3V，换算系数由官方的 5.0 改为 3.3。
  （提示：float 打印会引入软浮点库，体积敏感场合可改为打印整数毫伏。）

  源：https://docs.arduino.cc/built-in-examples/basics/ReadAnalogVoltage/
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
  // 把 0~1023 的读数换算成 0~3.3V 的电压：
  float voltage = sensorValue * (3.3 / 1023.0);
  // 打印电压值：
  Serial.println(voltage);
}
