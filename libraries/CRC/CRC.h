/*
  CRC.h — CW32L012x8 硬件 CRC16 计算单元 (WHXY)

  芯片自带 CRC 硬件单元，支持 8 种标准 CRC16 多项式预设，逐字节流式累加，
  适合给 Wire/SPI/串口自定义协议做校验。全部走 SPL（cw32l012_crc.h）。

  用法（一次性）：
      #include <CRC.h>
      uint16_t c = CRC.crc16(CRC16_MODBUS, buf, len);

  用法（流式，等价于一次性）：
      CRC.start(CRC16_MODBUS);
      CRC.update(part1, len1);
      CRC.update(part2, len2);
      uint16_t c = CRC.value();
*/

#pragma once

#include <Arduino.h>
#include "cw32l012_crc.h"   /* 提供 CRC16_IBM .. CRC16_XMODEM 模式常量 */

class CRCClass {
public:
    /* 使能 CRC 单元时钟（首次调用任意接口时也会自动使能） */
    void begin();

    /* 一次性计算：mode 见下，返回 CRC16 */
    uint16_t crc16(uint8_t mode, const uint8_t *data, uint16_t len);

    /* 流式计算：start 后可多次 update，value() 取当前结果 */
    void start(uint8_t mode);
    void update(uint8_t b);
    void update(const uint8_t *data, uint16_t len);
    uint16_t value();
};

extern CRCClass CRC;

/*
  硬件预设模式（同 SPL cw32l012_crc.h）：
    CRC16_IBM        0x00   poly 0x8005  init 0xFFFF  refin/refout true  xorout 0
    CRC16_MAXIM      0x01   poly 0x8005  init 0x0000  refin/refout true  xorout 0xFFFF
    CRC16_USB        0x02   poly 0x8005  init 0xFFFF  refin/refout true  xorout 0xFFFF
    CRC16_MODBUS     0x03   poly 0x8005  init 0xFFFF  refin/refout true  xorout 0
    CRC16_CCITT      0x04   poly 0x1021  init 0x0000  refin/refout true  xorout 0
    CRC16_CCITTFALSE 0x05   poly 0x1021  init 0xFFFF  refin/refout false xorout 0
    CRC16_X25        0x06   poly 0x1021  init 0xFFFF  refin/refout true  xorout 0xFFFF
    CRC16_XMODEM     0x07   poly 0x1021  init 0x0000  refin/refout false xorout 0
*/
