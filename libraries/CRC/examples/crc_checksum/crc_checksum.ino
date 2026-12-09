/*
  crc_checksum — CW32L012x8 硬件 CRC16 示例

  计算字符串 "123456789" 在 8 种标准 CRC16 模式下的校验值，
  并演示一次性接口与流式接口结果一致。
  打开串口监视器 115200 查看结果。
*/

#include <CRC.h>

const char kData[] = "123456789";

void setup() {
  Serial.begin(115200);
  while (!Serial) { }

  CRC.begin();
  const uint8_t *p = (const uint8_t *)kData;
  uint16_t len = 9;   // 不含结尾 '\0'

  struct { uint8_t mode; const char *name; } modes[] = {
    { CRC16_IBM,        "IBM       " },
    { CRC16_MAXIM,      "MAXIM     " },
    { CRC16_USB,        "USB       " },
    { CRC16_MODBUS,     "MODBUS    " },
    { CRC16_CCITT,      "CCITT     " },
    { CRC16_CCITTFALSE, "CCITT-FALS" },
    { CRC16_X25,        "X25       " },
    { CRC16_XMODEM,     "XMODEM    " },
  };

  for (auto &m : modes) {
    // 一次性计算
    uint16_t once = CRC.crc16(m.mode, p, len);
    // 流式计算：分两段喂，结果应当相同
    CRC.start(m.mode);
    CRC.update(p, 5);
    CRC.update(p + 5, len - 5);
    uint16_t stream = CRC.value();

    Serial.print(m.name);
    Serial.print("  0x");
    Serial.print(once, HEX);
    Serial.print("  (stream 0x");
    Serial.print(stream, HEX);
    Serial.println(")");
  }
}

void loop() {
}
