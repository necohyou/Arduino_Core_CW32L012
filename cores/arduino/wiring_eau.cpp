/**
 * wiring_eau.cpp — CW32L012 EAU（扩展计算单元）接入。
 *
 * 1. ARM EABI 整数除法运行时钩子：Cortex-M0+ 没有硬件除法指令，任何 32 位
 *    C 除法（a/b、a%b）都会调用 __aeabi_uidiv / __aeabi_idiv /
 *    __aeabi_uidivmod / __aeabi_idivmod。libgcc 用软件移位循环实现，这里改为
 *    走芯片自带的 EAU 硬件除法器。运算结果与 libgcc 完全一致（向零截断的
 *    C 语义，ARM EABI 调用约定：divmod 的商在 r0、余数在 r1）。
 * 2. isqrt32()：32 位整数开方，走 EAU 开方模式。
 *
 * 并发安全：EAU 是全局唯一单元，每次运算都在 PRIMASK 临界区内完成
 * （仅多几条指令），主程序与中断里的除法不会互相破坏。
 *
 * 边界语义（与 GCC 运行库行为一致）：
 *   n / 0          -> 0，      n % 0          -> n
 *   INT32_MIN / -1 -> INT32_MIN（硬件置溢出标志，此处直接给出约定结果）
 *
 * ABI 说明：__aeabi_*divmod 按 ARM EABI 要求"商在 r0、余数在 r1"返回，
 * 而 GCC 对 C 语言的 8 字节结构体返回值会附加隐藏的 sret 指针参数（实测
 * 反汇编确认），与运行库约定不符——因此这两个入口用汇编桩做寄存器级约定，
 * 再转调 C 辅助函数；纯 32 位返回的 uidiv/idiv 无此问题，直接用 C。
 */

#include "cw32l012.h"

#include <stdbool.h>

/* EAU 运算模式（CSR.MODE，见 cw32l012.h 的 EAU_TypeDef） */
#define EAU_MODE_UNSIGNED_DIV  0u
#define EAU_MODE_SIGNED_DIV    1u
#define EAU_MODE_SQRT          2u

/* EAU 初始化完成标志（.bss 清零 = false，语义正确） */
static bool s_eau_ready = false;
/* EAU 当前配置的运算模式（0 = 无符号除法，恰好也是复位值） */
static uint8_t s_eau_mode = 0;

/* 进入临界区并确保 EAU 时钟已开、模式为 mode；返回 PRIMASK 供 eau_exit 恢复 */
static uint32_t eau_enter(uint32_t mode)
{
    uint32_t primask = __get_PRIMASK();
    __disable_irq();
    if (!s_eau_ready) {
        cw_clock_periph_enable(CW_PERIPH_EAU);
        CW_EAU->CSR = 0u;               /* clear mode / flags */
        s_eau_ready = true;
    }
    if (s_eau_mode != mode) {
        if ((CW_EAU->CSR & EAU_CSR_BUSY_Msk) == 0u) {   /* not BUSY */
            CW_EAU->CSR = (CW_EAU->CSR & ~0x03u) | (mode & EAU_CSR_MODE_Msk);
            s_eau_mode = (uint8_t)mode;
        }
    }
    return primask;
}

static void eau_exit(uint32_t primask)
{
    if (primask == 0u) {
        __enable_irq();
    }
}

/* 启动一次运算并等待完成；quot / rem 允许传 0 表示不取 */
static void eau_run(uint32_t mode, uint32_t a, uint32_t b,
                    uint32_t *quot, uint32_t *rem)
{
    uint32_t primask = eau_enter(mode);
    CW_EAU->DIVIDEND = a;               /* writing DIVISOR starts the op */
    CW_EAU->DIVISOR  = b;
    while ((CW_EAU->CSR & EAU_CSR_BUSY_Msk) != 0u) {   /* BUSY */
    }
    if (quot) { *quot = CW_EAU->QUOTIENT; }
    if (rem)  { *rem  = CW_EAU->REMAINDER; }
    eau_exit(primask);
}

/* ---------------------- 运算辅助函数（C 接口） --------------------------- */
/* 注意：以下函数体内不得出现 C 的 / 或 % 运算（会递归回调钩子）。
   eau_abi.S 以汇编 bl 调用这四个名字，isqrt32 由 Arduino.h 以 extern "C"
   声明，所以这里必须保持 C 链接。                                        */

extern "C" {

uint32_t eau_udiv(uint32_t num, uint32_t den)
{
    uint32_t q = 0u;
    if (den == 0u) {
        return 0u;                      /* 约定：除 0 得 0 */
    }
    eau_run(EAU_MODE_UNSIGNED_DIV, num, den, &q, 0);
    return q;
}

void eau_udivmod(uint32_t num, uint32_t den, uint32_t *quot, uint32_t *rem)
{
    if (den == 0u) {
        *quot = 0u;
        *rem  = num;
        return;
    }
    eau_run(EAU_MODE_UNSIGNED_DIV, num, den, quot, rem);
}

int32_t eau_idiv(int32_t num, int32_t den)
{
    uint32_t q = 0u;
    if (den == 0) {
        return 0;
    }
    if (num == (-2147483647 - 1) && den == -1) {
        return (-2147483647 - 1);       /* 溢出：INT32_MIN / -1 */
    }
    eau_run(EAU_MODE_SIGNED_DIV, (uint32_t)num, (uint32_t)den, &q, 0);
    return (int32_t)q;
}

void eau_sdivmod(int32_t num, int32_t den, int32_t *quot, int32_t *rem)
{
    uint32_t q = 0u, m = 0u;
    if (den == 0) {
        *quot = 0;
        *rem  = num;
        return;
    }
    if (num == (-2147483647 - 1) && den == -1) {
        *quot = (-2147483647 - 1);
        *rem  = 0;
        return;
    }
    eau_run(EAU_MODE_SIGNED_DIV, (uint32_t)num, (uint32_t)den, &q, &m);
    *quot = (int32_t)q;
    *rem  = (int32_t)m;
    /* 统一为 C 的向零截断语义：余数符号跟随被除数。
       若硬件本就如此（与实测一致），以下修正不产生任何动作。 */
    if (*rem != 0 && ((*rem < 0) != (num < 0))) {
        *quot += 1;
        *rem  -= den;
    }
}

/* ----------------------- ARM EABI 运行库钩子 ----------------------------- */
/* 四个 __aeabi_* 入口在 eau_abi.S 中以汇编实现（LTO 兼容；C 实现会在
   -flto 链接时产生特殊运行库符号的未定义引用）。汇编桩直接尾调用/转调
   上面的 C 辅助函数，语义不变。 */

/* --------------------------- 用户可见 API -------------------------------- */

uint32_t isqrt32(uint32_t x)
{
    uint32_t q = 0u;
    eau_run(EAU_MODE_SQRT, x, 0u, &q, 0);
    return q;                           /* floor(sqrt(x)) */
}

} /* extern "C" */
