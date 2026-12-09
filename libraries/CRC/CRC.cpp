/*
  CRC.cpp — CW32L012x8 硬件 CRC16 计算单元 (WHXY)
  一次性计算走 SPL CRC16_Calc_8bit()；流式计算直接操作 CRC 的 CR/DR/RESULT
  寄存器（SPL 未提供流式接口）。写 CR 会按所选模式重新装载初值，因此
  start() 之后的多次 update() 与一次性计算结果一致。
*/

#include "CRC.h"
#include "cw32l012_sysctrl.h"

static bool s_crc_on = false;

static void crc_ensure(void)
{
    if (!s_crc_on) {
        Clock.enable(CW_PERIPH_CRC);
        s_crc_on = true;
    }
}

void CRCClass::begin(void)
{
    crc_ensure();
}

uint16_t CRCClass::crc16(uint8_t mode, const uint8_t *data, uint16_t len)
{
    crc_ensure();
    /* Same sequence as the SPL one-shot helper: reload the mode (which also
       reloads that mode's initial value), feed bytes through DR, read RESULT. */
    CW_CRC->CR = (uint32_t)mode;
    while (len--) {
        CW_CRC->DR = *data++;
    }
    return (uint16_t)CW_CRC->RESULT;
}

void CRCClass::start(uint8_t mode)
{
    crc_ensure();
    CW_CRC->CR = mode;              /* 选模式并装载该模式初值 */
}

void CRCClass::update(uint8_t b)
{
    CW_CRC->DR = b;
}

void CRCClass::update(const uint8_t *data, uint16_t len)
{
    while (len--) {
        CW_CRC->DR = *data++;
    }
}

uint16_t CRCClass::value(void)
{
    return (uint16_t)CW_CRC->RESULT;
}

CRCClass CRC;
