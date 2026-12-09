/*
  CORDIC.cpp — CW32L012x8 硬件 CORDIC 协处理器包装层（WHXY）

  数据约定（实板标定，Q1.31、32 次迭代、补偿开启）：
  - 角度域：写入/读出的 Z 均为 (弧度/π) 的 Q1.31，硬件原生支持 ±π 全象限；
  - COS/SIN：写 Z 触发，X=cos、Y=sin（一次运算双输出）；
  - ATAN2：写 X、写 Y 触发，Z=atan2(y,x)/π（X 寄存器同时给 hypot/2，弃用）；
  - ATAN：写 Y 触发，Z=atan(y)/π；
  - HYPOT：写 X、写 Y 触发，X=hypot(x,y)/2（Z 同时给 atan2/π，弃用）；
  - COSH/SINH：写 Z 触发（Z=x/2），X=cosh(x)/2、Y=sinh(x)/2（一次双输出）；
  - ATANH：写 Y 触发（Y=x/2），Z=atanh(x)/2；
  - LN：写 X 触发（X=M/2，M∈[0.25,0.5)），Z=ln(M)/4；
  - SQRT：写 X 触发（X=M/2），X=sqrt(M/2)。
  LN/SQRT 的输入有效域为 (0, 0.5]（超出如 0.75 结果错误），COSH/SINH/ATANH
  的输入有效域同为喂入寄存器 ≤0.5（|x|≤1；ATANH |x|≈0.8 起饱和），故包装层
  一律归一化/折半再喂硬件，atanh 经 ln 组合实现全量程；触发寄存器写错会永远
  等不到 EOC，故函数→触发寄存器按上表固定，不做轮询超时。
*/

#include "CORDIC.h"
#include "cw32l012_cordic.h"
#include "cw32l012_sysctrl.h"

#define CORDIC_CFG  ((1u << 7) | (15u << 8) | (1u << 12))  /* Q1.31 / 32 迭代 / 补偿 */
#define CORDIC_EOC  (1u << 16)

static const float PI_F    = 3.14159265358979f;
static const float INV_PI  = 0.31830988618379f;
static const float HALF_PI_F = 1.57079632679490f;   /* Common.h 的 HALF_PI 是 double 宏，避开以免引回双精度软浮点 */
static const float LN2_F   = 0.69314718055995f;

static bool s_clk_on = false;

/* float∈(-1,1) → Q1.31 截断；int32 → float。均纯整数换算（改指数域/拼尾数），
   不走软浮点，比 "×2^31 再强转" 的软浮点路径快且省代码。 */
static inline int32_t toQ31(float v) {
    union { float f; uint32_t u; } t = { v };
    int32_t e = (int32_t)((t.u >> 23) & 0xFF) - 127;  /* |v| = 1.m·2^e（掩掉符号位） */
    if (e < -24) return 0;                            /* 幅值过小，截为 0 */
    if (e >= 0)                                       /* |v| ≥ 1 饱和（-1.0 恰为 INT_MIN） */
        return (t.u & 0x80000000u) ? (int32_t)0x80000000 : (int32_t)0x7FFFFFFF;
    uint32_t m = (t.u & 0x7FFFFFu) | 0x800000u;
    uint32_t q = (e + 8 >= 0) ? (m << (e + 8)) : (m >> (-(e + 8)));
    return (t.u & 0x80000000u) ? -(int32_t)q : (int32_t)q;
}

static inline float fromQ31(int32_t v) {
    if (v == 0) return 0.0f;
    uint32_t sign = (uint32_t)v & 0x80000000u;
    uint32_t m = v < 0 ? (~(uint32_t)v + 1u) : (uint32_t)v;   /* 幅值（INT_MIN 安全） */
    int32_t e = 31 - __builtin_clz(m);                 /* m = 1.f·2^e */
    union { uint32_t u; float f; } t = {
        sign | ((uint32_t)(e + 96) << 23) | (((m << (31 - e)) >> 8) & 0x7FFFFFu)
    };
    return t.f;
}

/* v·2^k：直接改 float 指数域（纯整数，无软浮点）。
   仅当结果指数仍在 (0,254) 内有效，本层各调用点均已保证。 */
static inline float scalePow2(float v, int32_t k) {
    union { float f; uint32_t u; } t = { v };
    t.u += (uint32_t)k << 23;
    return t.f;
}

/* 拆 x = M·2^e（M∈[0.5,1)），返回 e，*m2 = (M/2) 的 Q1.31（∈[0.25,0.5)）。
   x 须为规格化正浮点数。 */
static int32_t splitPow2(float x, int32_t *m2) {
    union { float f; uint32_t u; } v = { x };
    *m2 = (int32_t)(0x20000000u + ((v.u & 0x7FFFFFu) << 6));   /* (M/2)·2^31 */
    return (int32_t)(v.u >> 23) - 126;
}

/* 单次硬件运算并取回 X/Y/Z。trig：0=X、1=Y、2=Z（写触发寄存器才启动） */
static void cordicOp(uint32_t func, uint32_t trig, int32_t x, int32_t y, int32_t z,
                     int32_t *rx, int32_t *ry, int32_t *rz) {
    if (!s_clk_on) { Clock.enable(CW_PERIPH_CORDIC); s_clk_on = true; }

    volatile uint32_t *regs[3] = { &CW_CORDIC->X, &CW_CORDIC->Y, &CW_CORDIC->Z };
    int32_t in[3] = { x, y, z };
    uint32_t pm = __get_PRIMASK();
    __disable_irq();                       /* 全程独占单元，中断安全 */

    CW_CORDIC->CSR = func | CORDIC_CFG;
    for (uint32_t r = 0; r < 3; r++) {
        if (r == trig) continue;
        while (CW_CORDIC->CSR & (1u << 17)) { }   /* BUSY */
        *regs[r] = (uint32_t)in[r];
    }
    (void)CW_CORDIC->X; (void)CW_CORDIC->Y; (void)CW_CORDIC->Z;  /* 读清历史 EOC */
    *regs[trig] = (uint32_t)in[trig];              /* 启动 */
    while (!(CW_CORDIC->CSR & CORDIC_EOC)) { }
    *rx = (int32_t)CW_CORDIC->X;
    *ry = (int32_t)CW_CORDIC->Y;
    *rz = (int32_t)CW_CORDIC->Z;                   /* 读结果清 EOC */

    if (!pm) __enable_irq();
}

void CORDICClass::sinCos(float rad, float &s, float &c) {
    if (rad >= PI_F || rad < -PI_F) {              /* 折回 (-π, π] */
        float k = rad * (0.5f / PI_F);
        k = (float)(int32_t)(k + (k < 0.0f ? -0.5f : 0.5f));
        rad -= k * (2.0f * PI_F);
    }
    int32_t rx, ry, rz;
    cordicOp(CORDIC_FUNC_COS, 2, 0, 0, toQ31(rad * INV_PI), &rx, &ry, &rz);
    c = fromQ31(rx);
    s = fromQ31(ry);
}

float CORDICClass::sin(float rad) {
    float s, c;
    sinCos(rad, s, c);
    return s;
}

float CORDICClass::cos(float rad) {
    float s, c;
    sinCos(rad, s, c);
    return c;
}

float CORDICClass::atan2(float y, float x) {
    if (x == 0.0f && y == 0.0f) return 0.0f;
    /* 按 2 的幂整体缩放到 (-1,1)（保比值，纯整数换指；±0 安全） */
    union { float f; uint32_t u; } a = { x }, b = { y };
    uint32_t ma = a.u & 0x7FFFFFFFu, mb = b.u & 0x7FFFFFFFu;
    int32_t e = (int32_t)((ma > mb ? ma : mb) >> 23) - 126;
    int32_t rx, ry, rz;
    cordicOp(CORDIC_FUNC_ATAN2, 1, toQ31(scalePow2(x, -e)), toQ31(scalePow2(y, -e)),
             0, &rx, &ry, &rz);
    return fromQ31(rz) * PI_F;
}

float CORDICClass::atan(float x) {
    int32_t rx, ry, rz;
    if (x > 1.0f) {                              /* atan(x) = π/2 - atan(1/x) */
        cordicOp(CORDIC_FUNC_ATAN, 1, 0, toQ31(1.0f / x), 0, &rx, &ry, &rz);
        return HALF_PI_F - fromQ31(rz) * PI_F;
    }
    if (x < -1.0f) {
        cordicOp(CORDIC_FUNC_ATAN, 1, 0, toQ31(1.0f / x), 0, &rx, &ry, &rz);
        return -HALF_PI_F - fromQ31(rz) * PI_F;
    }
    cordicOp(CORDIC_FUNC_ATAN, 1, 0, toQ31(x), 0, &rx, &ry, &rz);
    return fromQ31(rz) * PI_F;
}

void CORDICClass::sinhCosh(float x, float &s, float &c) {
    if (x > 88.0f)  { s = c = __builtin_inff(); return; }   /* 浮点域外 */
    if (x < -88.0f) { s = -__builtin_inff(); c = __builtin_inff(); return; }
    int n = 0;
    while (x > 1.0f || x < -1.0f) { x *= 0.5f; n++; }   /* 喂 z=x/2，硬件有效域 z≤0.5 */
    int32_t rx, ry, rz;
    cordicOp(CORDIC_FUNC_COSH, 2, 0, 0, toQ31(x * 0.5f), &rx, &ry, &rz);
    s = fromQ31(ry) * 2.0f;
    c = fromQ31(rx) * 2.0f;
    while (n--) {                            /* 倍角公式还原 */
        float s2 = s * (2.0f * c);
        c = c * c + s * s;
        s = s2;
    }
}

float CORDICClass::sinh(float x) {
    float s, c;
    sinhCosh(x, s, c);
    return s;
}

float CORDICClass::cosh(float x) {
    float s, c;
    sinhCosh(x, s, c);
    return c;
}

float CORDICClass::atanh(float x) {
    if (x >= 1.0f)  return (x > 1.0f) ? __builtin_nanf("") : __builtin_inff();
    if (x <= -1.0f) return (x < -1.0f) ? __builtin_nanf("") : -__builtin_inff();
    /* 硬件 ATANH 超 |x|≈0.8 饱和（实测），改走 ln 组合：
       atanh(x) = ½·ln((1+x)/(1-x))，LN 全量程可用 */
    return 0.5f * CORDIC.ln((1.0f + x) / (1.0f - x));
}

float CORDICClass::ln(float x) {
    if (x < 0.0f)  return __builtin_nanf("");
    if (x == 0.0f) return -__builtin_inff();
    int32_t m2, rx, ry, rz;
    int32_t e = splitPow2(x, &m2);               /* x = M·2^e */
    cordicOp(CORDIC_FUNC_LN, 0, m2, 0, 0, &rx, &ry, &rz);
    return fromQ31(rz) * 4.0f + (float)e * LN2_F;  /* ln(x)=ln(M)+e·ln2 */
}

float CORDICClass::sqrt(float x) {
    if (x < 0.0f)  return __builtin_nanf("");
    if (x == 0.0f) return 0.0f;
    int32_t m2, rx, ry, rz;
    int32_t e = splitPow2(x, &m2);               /* x = M·2^e = (M/2)·2^(e+1) */
    cordicOp(CORDIC_FUNC_SQRT, 0, m2, 0, 0, &rx, &ry, &rz);
    float r = fromQ31(rx);                       /* r = sqrt(M/2) */
    if ((e + 1) & 1) r *= 1.41421356237310f;     /* 指数为奇数时补 √2 */
    return scalePow2(r, (e + 1) >> 1);
}

float CORDICClass::hypot(float x, float y) {
    if (x == 0.0f) return y < 0 ? -y : y;
    if (y == 0.0f) return x < 0 ? -x : x;
    union { float f; uint32_t u; } a = { x }, b = { y };
    uint32_t ma = a.u & 0x7FFFFFFFu, mb = b.u & 0x7FFFFFFFu;
    int32_t e = (int32_t)((ma > mb ? ma : mb) >> 23) - 126;
    int32_t rx, ry, rz;
    cordicOp(CORDIC_FUNC_HYPOT, 1, toQ31(scalePow2(x, -e)), toQ31(scalePow2(y, -e)),
             0, &rx, &ry, &rz);
    return scalePow2(fromQ31(rx), e + 1);        /* X=hypot'/2，还原 2·2^e */
}

CORDICClass CORDIC;
