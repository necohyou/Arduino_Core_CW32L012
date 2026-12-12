/*
  ssd1327_show —— Futaba ELW1501AAR（1.5 寸 128×128，SSD1327，四线 SPI，外置升压）
                  的 16 级灰阶演示程序。

  运行平台：CW32L012 @147 MHz（PCLK 73.5 MHz），SPI1 SCK 18.375 MHz，面板扫描 120 Hz。
            占用 flash 37 320 B（57%）、RAM 4 792 B（58%）。

  一帧是怎么画出来的（全程没有整帧缓冲）
  ---------------------------------------------------------------------------
    面板被切成 4 条 32 行的「带（band）」。驱动手里只有两块 2 KiB 的带缓冲（bank），
    往一块里画的同时用 DMA 把另一块推出去，8 KiB 的 GDDRAM 流量完全藏在绘制时间里，
    整个动画只占 4 KiB 内存。

    场景回调会为每条要重绘的带调用一次，拿到的是已经裁剪到该带的画布，
    所以下面只管按整幅 128×128 去画，落到带外的像素由画布直接丢弃。

    脏带掩码：第 n 位对应 32n..32n+31 行。星云会飘过每一条带，因此四位全开；
    清掉某一位就保持那条带的 GDDRAM 不动，同时省掉一次渲染和 2 KiB 传输。

  帧预算（147 MHz / SPI 18.375 MHz）：30~34 fps
      约 3.6 ms  GDDRAM 传输（4 带 × 2 KiB），与绘制重叠，基本不占时间
      约 26 ms   绘制：场景按带跑四遍，所有图形都抗锯齿到 16 级灰阶

  画面元素（全部 4 bpp，由后往前叠）
  ---------------------------------------------------------------------------
    · 五团星云：散点尘埃（没有同心环、没有硬边）+ 差速旋涡 + 亮核，从屏幕中心向外飘
    · 静态底纹：1 px 细边框、四角括号、28 颗暗星、16 级灰阶条
    · 透视星流：48 个点朝观察者飞来，透视除法走 EAU 硬件除法器
    · 雷达扫掠：从中心射出 9 条逐渐变暗的臂
    · 李萨如曲线 3:2，120 段抗锯齿线段
    · 三层旋转方框（隧道），各自灰度、转速不同
    · 三瓣玫瑰线 r = cos(3a)
    · 脉动核心 + 四层灰度光环
    · 沿倾斜椭圆运动的粒子，带渐暗拖尾
    · 竖直渐变填充的三角形（2..13 级）
    · 10 齿齿轮（轮毂 + 辐条）
    · 三圈阿基米德螺线
    · 16 格灰阶条：灰度基准

  遥测（每 100 ms 重绘，直接叠在画面上，无底板无边框）
  ---------------------------------------------------------------------------
    FPS（最近 10 个 100 ms 窗口的均值）、芯片温度（℃）、CPU 主频（以 LSI 为基准实测）、
    SPI 频率（由主频和 CR1.BR 反算）、VDDA。温度与 VDDA 每秒采一次，两个频率每次重绘都更新。

  接线：CS=PA04  DC=PA02  RST=PA03  SCK=PA05  MOSI=PA07
*/

#include <SSD1327.h>
#include <RTC.h>
#include <Temperature.h>
#include <math.h>

/* ==========================================================================
   一、可调参数：想改行为，基本都在这一段
   ========================================================================== */

/* ---- 引脚 ---- */
#define PIN_CS  PA04
#define PIN_DC  PA02
#define PIN_RST PA03

/* ---- 脏带掩码 ----
   每 32 行一位：bit0 = 0..31 行 …… bit3 = 96..127 行。
   星云会飘过每条带，所以现在四位常开；清掉哪一位，那条带就保持上一帧的
   GDDRAM 内容，连带省掉一次渲染和 2 KiB 传输。 */
#define DIRTY_ALL    0x0F   /* 四条带全画 */
#define DIRTY_MOVING 0x0F   /* 当前每条带都有动态内容 */

/* ---- 遥测版式（文字逆时针转 90°，五行并排） ---- */
#define HUD_X        5      /* 行首，沿屏幕 Y 方向 */
#define HUD_Y        3      /* 第一行，沿屏幕 X 方向 */
#define HUD_LH       13     /* 行距 */
#define HUD_LINES    5      /* 行数 */
#define HUD_GLYPH_H  12     /* 字形高度（12 行点阵） */
#define HUD_TEXT_MAX 20     /* 最长一行 "CPU 146.5839MHz" + 结尾 0 */

/* ---- 星云 ---- */
#define NEB_COUNT    5      /* 同屏星云团数 */

/* ---- 频率测量 ----
   GTIM3 的预分频：让 16 位计数器约 0.46 s 才溢出一次，
   两次采样之间最多进位一次，无符号差值就够用。 */
#define TEL_PSC      511u   /* GTIM3 计数频率 = PCLK / 512 */

/* ==========================================================================
   二、全局对象与状态
   ========================================================================== */

SSD1327 panel(PIN_CS, PIN_DC, PIN_RST);   /* 屏：CS / DC / RST */

static uint32_t gFrame;                                  /* 帧号，整个场景的时间轴 */
static float    gFps;                                    /* 最近十个窗口的平均帧率 */
static char     gHudText[HUD_LINES][HUD_TEXT_MAX];       /* 五行遥测的待绘制字符串 */

/* ==========================================================================
   三、数学基础：三角函数表、定标乘法、哈希
   ========================================================================== */

/* 一个整圈 = 256，所以角度就是 uint8_t，加减天然回绕，不用取模。
   正弦用 Q7 定点（±127），够画 128 px 的屏幕，又省掉浮点。 */
static int8_t s_sinTable[256];

static void buildSinTable()
{
  for (int i = 0; i < 256; i++)
    s_sinTable[i] = (int8_t)lroundf(127.0f * sinf((float)i * 6.2831853f / 256.0f));
}

static inline int16_t SIN(uint8_t a) { return s_sinTable[a]; }
static inline int16_t COS(uint8_t a) { return s_sinTable[(uint8_t)(a + 64)]; }

/* v * sin(a)：把 Q7 的正弦还原回 v 的量纲 */
static inline int16_t mulQ7(int16_t v, int16_t q7) { return (int16_t)((v * q7) >> 7); }

/* 便宜又确定的哈希：星场和星云散点要"看着随机"，但必须每帧一样、且几乎不耗时 */
static inline uint8_t hash8(uint16_t x)
{
  x ^= (uint16_t)(x << 5);
  x ^= (uint16_t)(x >> 9);
  x  = (uint16_t)(x * 0x9E37u);
  return (uint8_t)(x >> 8);
}

/* ==========================================================================
   四、画布辅助
   ========================================================================== */

/* 行区间 [y0, y1] 与当前画布所在的带有没有交集？
   场景每条带都要整个跑一遍，绝大多数元素整块落在带外，这一句就能整体跳过。 */
static inline bool bandHit(const Canvas &c, int16_t y0, int16_t y1)
{
  return !(y1 < c.top() || y0 >= (int16_t)(c.top() + c.height()));
}

/* ==========================================================================
   五、带灰度渐变的扫描线多边形填充
   ========================================================================== */

/* 逐行填一个多边形，灰度从 gTop 线性过渡到 gBot——三角形和星形靠它一次
   铺出十几级灰。交点用 Q8 保存，所以每条扫描线的首末像素能按真实覆盖率
   混合，斜边上的锯齿就是这么消掉的。 */
static void fillPolyGrad(Canvas &c, const int16_t *xs, const int16_t *ys,
                         uint8_t n, uint8_t gTop, uint8_t gBot)
{
  int16_t ymin = ys[0], ymax = ys[0];
  for (uint8_t i = 1; i < n; i++) {
    if (ys[i] < ymin) ymin = ys[i];
    if (ys[i] > ymax) ymax = ys[i];
  }
  if (!bandHit(c, ymin, ymax)) return;

  int16_t y0 = c.top() > ymin ? c.top() : ymin;
  int16_t y1 = (int16_t)(c.top() + c.height() - 1);
  if (y1 > ymax) y1 = ymax;

  int16_t span = (int16_t)(ymax - ymin);
  if (span <= 0) span = 1;

  for (int16_t y = y0; y <= y1; y++) {
    int32_t xi[12];               /* 每条边与本行的交点，Q8 */
    uint8_t m = 0;

    for (uint8_t i = 0; i < n; i++) {
      uint8_t j = (uint8_t)((i + 1) % n);
      int16_t ya = ys[i], yb = ys[j];
      if ((ya <= y && yb > y) || (yb <= y && ya > y)) {
        int16_t xa = xs[i], xb = xs[j];
        /* 行中心 (y + 0.5) 与这条边的交点，Q8 */
        int32_t tq = (((int32_t)y - ya) << 8) + 128;
        xi[m++] = ((int32_t)xa << 8) + (int32_t)(xb - xa) * tq / ((int32_t)yb - ya);
      }
    }

    for (uint8_t a = 0; a + 1 < m; a++)          /* 交点少，冒泡足够 */
      for (uint8_t b = (uint8_t)(a + 1); b < m; b++)
        if (xi[b] < xi[a]) { int32_t s = xi[a]; xi[a] = xi[b]; xi[b] = s; }

    uint8_t g = (uint8_t)(gTop + (int32_t)(gBot - gTop) * (y - ymin) / span);
    for (uint8_t a = 0; a + 1 < m; a += 2)
      c.aaSpan(xi[a], xi[a + 1], y, Gray4(g));    /* 成对交点之间整段填充 */
  }
}

/* ==========================================================================
   六、静态底纹：边框、四角、暗星、灰阶条
   ========================================================================== */

/* 16 格递增灰度，既是装饰也是灰阶基准。
   模组相对帧缓冲转了 90°（屏幕是方的，只有不对称的图形能看出来），
   所以这里沿帧缓冲的 x 排开，到屏幕上正好是一条竖直的灰度尺。 */
static void drawRamp(Canvas &c)
{
  if (!bandHit(c, 116, 125)) return;
  for (uint8_t i = 0; i < 16; i++)
    c.fillRect((int16_t)(6 + i * 7), 116, 6, 10, Gray4(i));
}

/* 这一层永不变化，因此只在整帧重绘时才真正画一遍 */
static void drawBackdrop(Canvas &c)
{
  /* 1 px 细边框 + 四角加粗的括号，看着像取景框 */
  if (bandHit(c, 0, 127)) {
    c.strokeRect(1, 1, 126, 126, 1, Gray4(3));
    for (uint8_t k = 0; k < 4; k++) {
      int16_t x = (k & 1) ? 118 : 2;
      int16_t y = (k & 2) ? 118 : 2;
      c.fillRect(x, y, 8, 2, Gray4(9));
      c.fillRect(x, y, 2, 8, Gray4(9));
    }
  }

  /* 28 颗暗星，位置由哈希决定，绕开底部灰阶条 */
  for (uint8_t i = 0; i < 28; i++) {
    int16_t x = (int16_t)(hash8((uint16_t)(i * 37 + 3)) & 0x7F);
    int16_t y = (int16_t)(hash8((uint16_t)(i * 53 + 11)) & 0x6F);
    if (!bandHit(c, y, y)) continue;
    c.pixel(x, y, Gray4((uint8_t)(1 + (hash8((uint16_t)(i * 7)) & 1))));
  }

  drawRamp(c);
}

/* ==========================================================================
   七、星云：会自旋的散点尘埃
   ========================================================================== */

/* 天空是五团模糊的星云，不是螺旋线稿。用两条抗锯齿旋臂去"画"螺旋会像工程图，
   所以每团云都是一"场"单像素点：按半径推同心环，每环撒一把稀疏的点，
   灰度 = 径向衰减 × 两条宽臂 × 哈希抖动。

   关键是**角度用哈希打散**，不落在等距环上——等距会在 16 级灰阶上留下同心环，
   看着就是硬边；再叠 ±3 级团块噪声、外圈 1.5R 的稀疏尘埃，边就化进背景里了。

   每个点的角度还带一个与半径成正比的 twist，云就被卷成漩涡；整团再减去一个
   随帧号推进的相位，于是它反着卷的方向自转——真实旋涡星系的拖曳臂就是这样。

   离屏幕中心的距离每帧涨一两个像素：观察者在往前走，云就从中心飘向边框，
   和下面的星流同向。五团的方位角彼此错开五分之一圈，起始距离也错开，
   所以永远铺满整屏，不会挤在半个屏幕里。 */

struct Nebula {
  uint8_t ang;     /* 方位角，0..255 = 一圈 */
  uint8_t phase;   /* 初始距离 */
  uint8_t speed;   /* 每帧前进的速率 */
  uint8_t spin;    /* 自转相位 */
  uint8_t seed;    /* 形状随机种子 */
};

static Nebula gNebulae[NEB_COUNT];

/* 臂亮度：16 级臂角 × 6 级径向斜坡（单位 1/16）。
   内圈是平的（保持圆团），外圈才显出两条宽臂。 */
static const uint8_t s_armW[6][16] = {
  {10,10,10,10,10,10,10,10,10,10,10,10,10,10,10,10},
  {10,10,10,10,10,10,10,10,10,10,10,10,10,10,10,10},
  {10,10,10,10,10,11,11,11,11,11,11,11,11,11,11,11},
  {10,10,10,11,11,11,11,12,12,12,12,12,12,13,13,13},
  {10,10,11,11,11,12,12,12,13,13,13,13,14,14,14,14},
  {9,9,10,10,11,12,13,13,13,14,14,15,15,16,16,16}
};

/* 抖动表：让云保持颗粒感而不是糊成色带，幅度 ±1 级 */
static const int8_t s_dither[8] = { -1, 0, 1, 0, -1, 1, 0, 0 };

static void nebInit()
{
  for (uint8_t i = 0; i < NEB_COUNT; i++) {
    gNebulae[i].ang   = (uint8_t)((i * 256u) / NEB_COUNT + (hash8((uint16_t)(i * 97 + 3)) & 31));
    gNebulae[i].phase = (uint8_t)((i * 128u) / NEB_COUNT + (hash8((uint16_t)(i * 31 + 7)) & 11));
    gNebulae[i].speed = (uint8_t)(7u + (hash8((uint16_t)(i * 71 + 5)) & 7u));  /* 约 1~1.6 px/帧 */
    gNebulae[i].spin  = (uint8_t)hash8((uint16_t)(i * 53 + 61));
    gNebulae[i].seed  = (uint8_t)hash8((uint16_t)(i * 149 + 11));
  }
}

/* 画一团云。
   边缘不"像剪出来的"靠两件事：径向衰减用线性（云体才饱满，不会缩成一个环），
   外圈的衰减叠加稀疏化，让它碎成散点而不是收在一条线上。
   这里刻意不用随 r 变化的轮廓遮罩——那会整圈整圈地丢点，屏幕上就是一圈圈同心弧。 */
static void drawNebula(Canvas &c, int16_t cx, int16_t cy, int16_t R,
                       uint8_t phase, uint8_t seed)
{
  /* 中心亮核 */
  for (int16_t dy = -2; dy <= 2; dy++)
    for (int16_t dx = -2; dx <= 2; dx++)
      if ((int16_t)(dx * dx + dy * dy) <= 5)
        c.pixel((int16_t)(cx + dx), (int16_t)(cy + dy), Gray4(15));

  const int16_t R2 = (int16_t)(R + (R >> 1));    /* 外侧还有 0.5R 的稀薄尘埃 */

  for (int16_t r = 1; r <= R2; r++) {
    const uint8_t  inner = (uint8_t)(r <= R);
    const uint8_t  n     = inner ? (uint8_t)(3 + 6 * r) : (uint8_t)(1 + 2 * r);  /* 该环撒点数 */
    const uint8_t  twist = (uint8_t)(r * 18);                    /* 旋涡：每圈多转一点 */
    const uint8_t *arm   = s_armW[(uint8_t)(r < 5 ? r : 5)];
    int16_t v0 = inner ? (int16_t)((160 - (int16_t)((r * 140) / R)) >> 4) : 1;
    if (inner && v0 < 2) v0 = 2;                                 /* 边缘留 2 级余量 */

    for (uint8_t s = 0; s < n; s++) {
      /* 角度用哈希撒开，不落在等距环上：既没有辐条也没有轮廓 */
      const uint8_t a0 = (uint8_t)hash8((uint16_t)(r * 71 + s * 131 + seed * 97));
      const uint8_t w  = arm[(uint8_t)((COS((uint8_t)(2u * (uint8_t)(a0 - twist))) + 128) >> 4)];

      /* 按臂权重做概率剔除，臂只剩"疏密差"，不会变成两条亮线 */
      if ((uint8_t)(hash8((uint16_t)(a0 * 37 + r * 11 + seed)) & 127) > (uint8_t)(55 + w))
        continue;

      int16_t v = (int16_t)((v0 * (uint16_t)(88u + (w >> 1))) >> 7);   /* 亮度按臂调制 */
      v += (int16_t)(hash8((uint16_t)(a0 * 13 + r * 7 + seed * 5)) & 7) - 3;  /* 团块噪声 */
      v += s_dither[(uint8_t)(r + s) & 7];                                 /* 抖动 */
      if (v <= 0) continue;
      if (v > 15) v = 15;

      const uint8_t a = (uint8_t)(a0 - twist - phase);
      const int16_t x = (int16_t)(cx + mulQ7(r, COS(a)));
      const int16_t y = (int16_t)(cy + mulQ7(r, SIN(a)));
      if ((uint16_t)x > 127u || (uint16_t)y > 127u) continue;
      c.pixel(x, y, Gray4((uint8_t)v));
    }
  }
}

/* 五团云的调度：各自沿自己的方位角向外飘，越远越小 */
static void drawNebulae(Canvas &c, uint32_t frame)
{
  const int16_t cx = 64, cy = 60;

  for (uint8_t i = 0; i < NEB_COUNT; i++) {
    const Nebula &g = gNebulae[i];

    const uint16_t d = (uint16_t)((g.phase + ((frame * g.speed) >> 3)) & 127u);
    if (d < 6) continue;                       /* 还藏在核心后面，先不画 */

    const int16_t x = (int16_t)(cx + mulQ7((int16_t)d, COS(g.ang)));
    const int16_t y = (int16_t)(cy + mulQ7((int16_t)d, SIN(g.ang)));
    if (x < -18 || x > 146 || y < -18 || y > 146) continue;
    if (!bandHit(c, (int16_t)(y - 18), (int16_t)(y + 18))) continue;

    const int16_t R    = (int16_t)(10 + (d >> 4));                  /* 10..17 px，越近越大 */
    const uint8_t spin = (uint8_t)(g.spin - (uint8_t)(frame * (1u + (i & 1u))));

    drawNebula(c, x, y, R, spin, g.seed);
  }
}

/* ==========================================================================
   八、场景元素
   ========================================================================== */

/* 透视星流：每个点方向固定、深度逐帧减小，投影半径越来越大，
   冲出屏幕后回到地平线重来。x/z、y/z 走 EAU 硬件除法。 */
static void drawWarp(Canvas &c, uint32_t frame)
{
  for (uint8_t i = 0; i < 48; i++) {
    uint16_t s  = (uint16_t)(i * 977 + 41);
    int16_t  ax = (int16_t)((int16_t)hash8(s) - 128) * 2;
    int16_t  ay = (int16_t)((int16_t)hash8((uint16_t)(s + 101)) - 128) * 2;

    uint8_t z = (uint8_t)(hash8((uint16_t)(s + 57)) - (uint8_t)(frame * 3));
    if (z < 22) z = 22;                        /* 别除到 0 */

    int16_t x = (int16_t)(64 + (int32_t)ax * 34 / z);
    int16_t y = (int16_t)(60 + (int32_t)ay * 34 / z);
    if ((uint16_t)x >= 128 || (uint16_t)y >= 108) continue;

    /* 近大远小、近亮远暗：远处只留一点灰，近处是带拖尾的白点 */
    uint8_t g = z > 190 ? 3 : z > 130 ? 6 : z > 70 ? 10 : 14;
    uint8_t a = z > 190 ? 5 : 15;
    c.blend(x, y, Gray4(g), a);
    if (z <= 90) {
      c.blend((int16_t)(x + 1), y, Gray4(8), 9);
      c.blend((int16_t)(x - 1), y, Gray4(8), 9);
      c.blend(x, (int16_t)(y + 1), Gray4(7), 7);
      c.blend(x, (int16_t)(y - 1), Gray4(7), 7);
    }
  }
}

/* 雷达扫掠：一条最亮的主臂，加八条越来越暗的旧臂，整屏扫过一个扇形 */
static void drawSweep(Canvas &c, uint8_t startAngle)
{
  static const uint8_t g[9] = { 15, 13, 11, 9, 7, 6, 5, 4, 3 };

  if (!bandHit(c, 2, 122)) return;

  for (uint8_t k = 0; k < 9; k++) {
    uint8_t a = (uint8_t)(startAngle - k * 6);
    int16_t x = (int16_t)(64 + mulQ7(58, COS(a)));
    int16_t y = (int16_t)(62 + mulQ7(46, SIN(a)));
    c.aaLine(64, 62, x, y, 1, Gray4(g[k]));
  }
}

/* 李萨如曲线 x = sin(3a)、y = sin(2a)：一条闭合曲线，扫过整块屏并自交，
   顺带把每条带的渲染都验证一遍。 */
static void drawLissajous(Canvas &c, uint8_t phase)
{
  const uint8_t steps = 120;
  static int16_t px, py;

  px = 0; py = 0;
  for (uint8_t i = 0; i <= steps; i++) {
    uint8_t a = (uint8_t)(i * 2);                       /* 0..240，不到一圈 */
    int16_t x = (int16_t)(64 + mulQ7(56, SIN((uint8_t)(a * 3 + phase))));
    int16_t y = (int16_t)(60 + mulQ7(40, SIN((uint8_t)(a * 2))));
    if (i) c.aaLine(px, py, x, y, 1, Gray4(6));
    px = x; py = y;
  }
}

/* 隧道：三个同心方框，各自转速与灰度，靠一个矩形图元做出纵深感 */
static void drawTunnel(Canvas &c, uint32_t frame)
{
  for (uint8_t i = 0; i < 3; i++) {
    int16_t r = (int16_t)(36 - i * 9);
    if (!bandHit(c, (int16_t)(62 - r), (int16_t)(62 + r))) continue;

    uint8_t w = (uint8_t)(2 + i);
    uint8_t a = (i & 1) ? (uint8_t)(0 - frame * w) : (uint8_t)(frame * w);

    int16_t xs[4], ys[4];
    for (uint8_t k = 0; k < 4; k++) {
      uint8_t q = (uint8_t)(a + 32 + k * 64);           /* 四个角 */
      xs[k] = (int16_t)(64 + mulQ7(r, COS(q)));
      ys[k] = (int16_t)(62 + mulQ7(r, SIN(q)));
    }
    for (uint8_t k = 0; k < 4; k++) {
      uint8_t j = (uint8_t)((k + 1) & 3);
      c.aaLine(xs[k], ys[k], xs[j], ys[j], 1, Gray4((uint8_t)(3 + i * 2)));
    }
  }
}

/* 三瓣玫瑰线 r = cos(3a)，一笔画完 */
static void drawRose(Canvas &c, int16_t cx, int16_t cy, int16_t r, uint8_t phase)
{
  if (!bandHit(c, (int16_t)(cy - r), (int16_t)(cy + r))) return;

  int16_t px = 0, py = 0;
  for (uint8_t i = 0; i <= 96; i++) {
    uint8_t a  = (uint8_t)(i * 8 >> 1);               /* 0..384，一圈半 */
    int16_t rr = mulQ7(r, COS((uint8_t)(a * 3 + phase)));
    int16_t x  = (int16_t)(cx + mulQ7(rr, COS(a)));
    int16_t y  = (int16_t)(cy + mulQ7(rr, SIN(a)));
    if (i) c.aaLine(px, py, x, y, 1, Gray4(8));
    px = x; py = y;
  }
}

/* 脉动核心 + 三层光环：四级径向灰度 */
static void drawCore(Canvas &c, int16_t cx, int16_t cy, uint8_t t)
{
  int16_t r = (int16_t)(8 + (SIN((uint8_t)(t * 4)) >> 6));
  if (!bandHit(c, (int16_t)(cy - r - 10), (int16_t)(cy + r + 10))) return;

  c.aaDisc(cx, cy, r, Gray4(15));
  c.aaRing(cx, cy, (int16_t)(r + 3), 1, Gray4(9));
  c.aaRing(cx, cy, (int16_t)(r + 6), 1, Gray4(5));
  c.aaRing(cx, cy, (int16_t)(r + 9), 1, Gray4(2));
}

/* 三个粒子沿倾斜椭圆跑，每个带两级渐暗的拖尾 */
static void drawParticles(Canvas &c, uint8_t t, uint8_t rot)
{
  if (!bandHit(c, 38, 84)) return;

  const int16_t rx = 46, ry = 18;
  for (uint8_t k = 0; k < 3; k++) {
    for (uint8_t trail = 0; trail < 3; trail++) {
      uint8_t a = (uint8_t)(t * 6 + k * 85 - trail * 9);
      int16_t lx = mulQ7(rx, COS(a));
      int16_t ly = mulQ7(ry, SIN(a));
      /* 绕中心旋转 rot 之后再平移 */
      int16_t x = (int16_t)(64 + mulQ7(lx, COS(rot)) - mulQ7(ly, SIN(rot)));
      int16_t y = (int16_t)(62 + mulQ7(lx, SIN(rot)) + mulQ7(ly, COS(rot)));
      if (!bandHit(c, y, y)) continue;
      if (trail == 0) {
        c.aaDisc(x, y, 2, Gray4(15));
      } else {
        c.blend(x, y, Gray4(11), (uint8_t)(trail == 1 ? 7 : 3));
      }
    }
  }
}

/* 等边三角形，整体竖直渐变填充，再描一圈亮边 */
static void drawTriangle(Canvas &c, int16_t cx, int16_t cy, int16_t r, uint8_t rot)
{
  int16_t xs[3], ys[3];
  for (uint8_t i = 0; i < 3; i++) {
    uint8_t a = (uint8_t)(rot + i * 85);
    xs[i] = (int16_t)(cx + mulQ7(r, COS(a)));
    ys[i] = (int16_t)(cy + mulQ7(r, SIN(a)));
  }
  fillPolyGrad(c, xs, ys, 3, 2, 13);

  for (uint8_t i = 0; i < 3; i++) {
    uint8_t j = (uint8_t)((i + 1) % 3);
    c.aaLine(xs[i], ys[i], xs[j], ys[j], 1, Gray4(15));
  }
}

/* 齿轮：外圈在齿顶/齿根半径之间来回，内圈是轮毂加六根辐条 */
static void drawGear(Canvas &c, int16_t cx, int16_t cy, int16_t r,
                     uint8_t teeth, uint8_t rot, Gray4 color)
{
  if (!bandHit(c, (int16_t)(cy - r), (int16_t)(cy + r))) return;

  int16_t px = 0, py = 0;
  uint8_t n = (uint8_t)(teeth * 2);

  for (uint8_t i = 0; i <= n; i++) {
    int16_t rr = (i & 1) ? (int16_t)(r * 3 / 4) : r;
    uint8_t a = (uint8_t)(rot + (int16_t)i * 128 / teeth);
    int16_t x = (int16_t)(cx + mulQ7(rr, COS(a)));
    int16_t y = (int16_t)(cy + mulQ7(rr, SIN(a)));
    if (i) c.aaLine(px, py, x, y, 1, color);
    px = x; py = y;
  }

  c.aaRing(cx, cy, (int16_t)(r / 3), 1, Gray4(6));

  for (uint8_t i = 0; i < 6; i++) {
    uint8_t a = (uint8_t)(rot + i * 42);
    c.aaLine(cx, cy,
             (int16_t)(cx + mulQ7((int16_t)(r * 2 / 3), COS(a))),
             (int16_t)(cy + mulQ7((int16_t)(r * 2 / 3), SIN(a))),
             1, Gray4(4));
  }
}

/* 阿基米德螺线：半径随角度线性增长 */
static void drawSpiral(Canvas &c, int16_t cx, int16_t cy, int16_t rmax,
                       uint8_t turns, uint8_t rot)
{
  if (!bandHit(c, (int16_t)(cy - rmax), (int16_t)(cy + rmax))) return;

  const uint16_t steps = (uint16_t)turns * 32;
  int16_t px = 0, py = 0;

  for (uint16_t k = 0; k <= steps; k++) {
    int16_t r = (int16_t)(2 + (int32_t)(rmax - 2) * k / steps);
    uint8_t a = (uint8_t)(rot + (uint8_t)(((uint32_t)k * 256 * turns) / steps));
    int16_t x = (int16_t)(cx + mulQ7(r, COS(a)));
    int16_t y = (int16_t)(cy + mulQ7(r, SIN(a)));
    if (k) c.aaLine(px, py, x, y, 1, Gray4(10));
    px = x; py = y;
  }
}

/* ==========================================================================
   九、遥测：以 LSI 为基准实测主频
   ========================================================================== */

/*
  CPU 与 SPI 共用一个时基：RTC 跑在 LSI 上，它的 1 Hz 中断定义"一秒"；
  GTIM3 由 PCLK 驱动，数一数这一秒里有多少个 PCLK 计数。

      HCLK = 计数 × (PSC + 1) × pclkDiv

  LSI 是自由振荡的 RC，所以量到的是真实时钟，代价是 LSI 自身的精度
  （这颗片子约千分之几）。PSC 选得让计数器约 0.46 s 才溢出一次，
  两次采样之间最多进位一次，无符号差值就够用。
*/

static volatile uint32_t s_cpuHz;      /* 实测主频，1 Hz 刷新一次 */
static uint32_t s_cntLast;             /* 上次读到的 GTIM3 计数 */
static uint64_t s_ticksTotal;          /* 累计计数 */
static uint64_t s_ticksAtSec;          /* 上一秒时的累计值 */

/* 把 16 位计数器折进 64 位累计值；差值是无符号的，进位不用特殊处理 */
static inline void tickSample()
{
  __disable_irq();
  uint16_t c = (uint16_t)CW_GTIM3->CNT;
  s_ticksTotal += (uint16_t)(c - (uint16_t)s_cntLast);
  s_cntLast = c;
  __enable_irq();
}

/* RTC 秒沿：正好过去一个 LSI 秒 */
static void onRtcSecond()
{
  tickSample();
  uint32_t d = (uint32_t)(s_ticksTotal - s_ticksAtSec);
  s_ticksAtSec = s_ticksTotal;

  uint64_t pclk = (uint64_t)d * (TEL_PSC + 1);
  s_cpuHz = (uint32_t)(pclk * Clock.config().pclkDiv);
}

/* ==========================================================================
   十、遥测文字：字体、绘制、数字格式化
   ========================================================================== */

/* Ark Pixel 10px proportional 子集（TakWolf，SIL OFL 1.1，
   来自 ark-pixel-10px-proportional-zh_hans.bdf）。
   一格 12 行 × 10 列，bit0 是最左列；基线在第 10 行下面，
   所以拉丁大写从第 4 行起笔，而 ℃ 这种全角符号占 3..10 行。
   只保留这块屏会打印的 25 个字符：650 字节，而不是整套 300 KiB 字体。
   字宽是比例字宽，因此 putChar() 要返回笔位步进。 */
struct HudGlyph { uint8_t adv; uint16_t row[HUD_GLYPH_H]; };

static const HudGlyph HUD_FONT[] = {
  { 5, { 0x000, 0x000, 0x000, 0x000, 0x006, 0x009, 0x00D, 0x00B, 0x009, 0x009, 0x006, 0x000 } },   /* 0 */
  { 5, { 0x000, 0x000, 0x000, 0x000, 0x004, 0x006, 0x004, 0x004, 0x004, 0x004, 0x00E, 0x000 } },   /* 1 */
  { 5, { 0x000, 0x000, 0x000, 0x000, 0x006, 0x009, 0x008, 0x004, 0x002, 0x001, 0x00F, 0x000 } },   /* 2 */
  { 5, { 0x000, 0x000, 0x000, 0x000, 0x006, 0x009, 0x008, 0x004, 0x008, 0x009, 0x006, 0x000 } },   /* 3 */
  { 5, { 0x000, 0x000, 0x000, 0x000, 0x00C, 0x00A, 0x00A, 0x009, 0x009, 0x00F, 0x008, 0x000 } },   /* 4 */
  { 5, { 0x000, 0x000, 0x000, 0x000, 0x00F, 0x001, 0x001, 0x007, 0x008, 0x008, 0x007, 0x000 } },   /* 5 */
  { 5, { 0x000, 0x000, 0x000, 0x000, 0x006, 0x009, 0x001, 0x007, 0x009, 0x009, 0x006, 0x000 } },   /* 6 */
  { 5, { 0x000, 0x000, 0x000, 0x000, 0x00F, 0x008, 0x008, 0x004, 0x004, 0x002, 0x002, 0x000 } },   /* 7 */
  { 5, { 0x000, 0x000, 0x000, 0x000, 0x006, 0x009, 0x009, 0x006, 0x009, 0x009, 0x006, 0x000 } },   /* 8 */
  { 5, { 0x000, 0x000, 0x000, 0x000, 0x006, 0x009, 0x009, 0x00E, 0x008, 0x009, 0x006, 0x000 } },   /* 9 */
  { 4, { 0x000, 0x000, 0x000, 0x000, 0x000, 0x000, 0x000, 0x000, 0x000, 0x000, 0x002, 0x000 } },   /* . */
  { 5, { 0x000, 0x000, 0x000, 0x000, 0x000, 0x000, 0x000, 0x000, 0x000, 0x000, 0x000, 0x000 } },   /*   */
  { 6, { 0x000, 0x000, 0x000, 0x000, 0x00E, 0x011, 0x001, 0x001, 0x001, 0x011, 0x00E, 0x000 } },   /* C */
  { 6, { 0x000, 0x000, 0x000, 0x000, 0x01F, 0x001, 0x001, 0x00F, 0x001, 0x001, 0x001, 0x000 } },   /* F */
  { 8, { 0x000, 0x000, 0x000, 0x000, 0x041, 0x063, 0x063, 0x055, 0x055, 0x049, 0x049, 0x000 } },   /* M */
  { 6, { 0x000, 0x000, 0x000, 0x000, 0x00F, 0x011, 0x011, 0x00F, 0x001, 0x001, 0x001, 0x000 } },   /* P */
  { 6, { 0x000, 0x000, 0x000, 0x000, 0x00E, 0x011, 0x001, 0x00E, 0x010, 0x011, 0x00E, 0x000 } },   /* S */
  { 6, { 0x000, 0x000, 0x000, 0x000, 0x01F, 0x004, 0x004, 0x004, 0x004, 0x004, 0x004, 0x000 } },   /* T */
  { 6, { 0x000, 0x000, 0x000, 0x000, 0x011, 0x011, 0x00A, 0x00A, 0x00A, 0x004, 0x004, 0x000 } },   /* V */
  { 4, { 0x000, 0x000, 0x000, 0x000, 0x007, 0x002, 0x002, 0x002, 0x002, 0x002, 0x007, 0x000 } },   /* I */
  { 5, { 0x000, 0x000, 0x000, 0x000, 0x000, 0x000, 0x00F, 0x004, 0x002, 0x001, 0x00F, 0x000 } },   /* z */
  { 6, { 0x000, 0x000, 0x000, 0x000, 0x011, 0x011, 0x011, 0x01F, 0x011, 0x011, 0x011, 0x000 } },   /* H */
  { 6, { 0x000, 0x000, 0x000, 0x000, 0x000, 0x000, 0x000, 0x000, 0x01F, 0x000, 0x000, 0x000 } },   /* - */
  { 10, { 0x000, 0x000, 0x000, 0x002, 0x0E5, 0x112, 0x010, 0x010, 0x010, 0x110, 0x0E0, 0x000 } },   /* U+2103 */
  { 6, { 0x000, 0x000, 0x000, 0x000, 0x011, 0x011, 0x011, 0x011, 0x011, 0x011, 0x00E, 0x000 } },   /* U */
};

/* 字符 → 字形下标；'~' 是 ℃ 的替身（源文件保持纯 ASCII） */
static int8_t glyphIndex(char ch)
{
  if (ch >= '0' && ch <= '9') return (int8_t)(ch - '0');
  switch (ch) {
    case '.': return 10;  case ' ': return 11;  case 'C': return 12;
    case 'F': return 13;  case 'M': return 14;  case 'P': return 15;
    case 'S': return 16;  case 'T': return 17;  case 'V': return 18;
    case 'I': return 19;  case 'z': return 20;  case 'H': return 21;
    case '-': return 22;  case '~': return 23;   /* ~ 显示成 ℃ */
    case 'U': return 24;
    default:  return -1;
  }
}

/* 画一个字：字形逆时针转 90° 贴到屏上——字形的列沿线方向（屏幕 Y），
   行跨行方向（屏幕 X）。每个点都走 pixelContrast()，亮底变黑字、暗底变白字，
   不铺底板也能读。返回笔位步进。 */
static int16_t putChar(Canvas &c, int16_t sx, int16_t sy, char ch)
{
  int8_t gi = glyphIndex(ch);
  if (gi < 0) return 0;
  const HudGlyph *g = &HUD_FONT[gi];

  /* 一句比较就能在八条带里的六条上整字跳过 */
  if (bandHit(c, sy, (int16_t)(sy + HUD_GLYPH_H - 1)))
    for (uint8_t r = 0; r < HUD_GLYPH_H; r++) {
      uint16_t bits = g->row[r];
      if (!bits) continue;
      for (uint8_t x = 0; x < 10; x++)
        if (bits & (1u << x))
          c.pixelContrast((int16_t)(sx + x), (int16_t)(sy + r));
    }
  return (int16_t)g->adv;
}

/* 把五行文字贴着画面上沿往上排（屏幕方向），最后统一画 */
static void drawHud(Canvas &c)
{
  if (!bandHit(c, (int16_t)(HUD_Y + 1),
               (int16_t)(HUD_Y + 1 + (HUD_LINES - 1) * HUD_LH + HUD_GLYPH_H)))
    return;

  for (uint8_t i = 0; i < HUD_LINES; i++) {
    int16_t sy = (int16_t)(HUD_Y + 1 + i * HUD_LH);
    int16_t sx = HUD_X;
    for (uint8_t k = 0; gHudText[i][k]; k++)
      sx += putChar(c, sx, sy, gHudText[i][k]);
  }
}

/* 数字格式化：不用 printf（它会拖进来约 6 KiB） */
static char *putU32(char *p, uint32_t v)
{
  char tmp[10];
  uint8_t n = 0;
  do { tmp[n++] = (char)('0' + (v % 10u)); v /= 10u; } while (v);
  while (n) *p++ = tmp[--n];
  return p;
}

/* "标签" + value/10^frac（固定 frac 位小数）+ "单位" */
static void hudLine(char *dst, const char *label, int32_t scaled,
                    uint8_t frac, const char *unit)
{
  char *p = dst;
  while (*label) *p++ = *label++;

  uint32_t mag = (uint32_t)scaled;
  if (scaled < 0) { *p++ = '-'; mag = (uint32_t)(-scaled); }

  uint32_t div = 1;
  for (uint8_t i = 0; i < frac; i++) div *= 10u;
  p = putU32(p, mag / div);
  if (frac) {
    *p++ = '.';
    uint32_t f = mag % div;
    for (uint32_t t = div / 10u; t; t /= 10u) *p++ = (char)('0' + (f / t) % 10u);
  }
  while (*unit) *p++ = *unit++;
  *p = 0;
}

/* 填满五行文字：先测 VDDA，再让温度传感器用它做校准 */
static void hudRefresh()
{
  /* 两路 ADC 每秒只读一次：结温和 VDDA 都是缓变的，而一次转换要 1 ms 以上，
     文字却每 100 ms 就要重画一遍。两个频率直接读寄存器，几乎不花时间。 */
  static float v = 3.3f, tc = 25.0f;
  static uint32_t tAdc = 0;
  if (tAdc == 0 || millis() - tAdc >= 1000) {
    tAdc = millis();
    float vv = Temperature.readVdda(8);
    if (vv > 2.0f && vv < 4.0f) Temperature.setVdda(vv);
    v  = vv;
    tc = Temperature.readCelsius(8);
  }

  uint32_t cpuHz = s_cpuHz ? s_cpuHz : Clock.hclkHz();   /* 第一个 lsi 秒之前先用标称值 */
  uint32_t pdiv  = Clock.config().pclkDiv;
  uint32_t br    = (uint32_t)((CW_SPI1->CR1 >> 24) & 0x7Fu);   /* SPI1 CR1.BR */
  uint32_t spiHz = (cpuHz / pdiv) / (2u * (br + 1u));

  hudLine(gHudText[0], "FPS ", (int32_t)(gFps * 10.0f + 0.5f), 1, "");
  hudLine(gHudText[1], "T ",   (int32_t)(tc * 100.0f + (tc < 0 ? -0.5f : 0.5f)), 2, "~");
  hudLine(gHudText[2], "CPU ", (int32_t)(((uint64_t)cpuHz * 10000ull + 500000ull) / 1000000ull), 4, "MHz");
  hudLine(gHudText[3], "SPI ", (int32_t)(((uint64_t)spiHz * 10000ull + 500000ull) / 1000000ull), 4, "MHz");
  hudLine(gHudText[4], "V ",   (int32_t)(v * 1000.0f + 0.5f), 3, "V");
}

/* ==========================================================================
   十一、场景合成：一条带画一遍，从后往前叠
   ========================================================================== */

static void scene(Canvas &c, int32_t frame)
{
  const uint8_t t   = (uint8_t)frame;
  const uint8_t rot = (uint8_t)(frame >> 2);      /* 椭圆慢慢自转 */

  c.clear(Gray4(0));

  drawNebulae(c, (uint32_t)frame);      /* 天空压在最底下 */
  drawBackdrop(c);

  drawWarp(c, (uint32_t)frame);
  drawSweep(c, (uint8_t)(frame * 3));
  drawLissajous(c, t);
  drawTunnel(c, (uint32_t)frame);

  drawRose(c, 110, 22, 11, (uint8_t)(frame * 3));   /* 让开左侧文字带 */

  drawCore(c, 64, 62, t);
  drawParticles(c, t, rot);

  drawGear(c, 19, 97, 11, 10, (uint8_t)(frame * 2), Gray4(9));
  drawSpiral(c, 108, 96, 12, 3, (uint8_t)(0 - frame * 3));

  drawTriangle(c, 110, 52, 12, (uint8_t)(frame * 2));  /* 玫瑰线下方，同一条空带 */

  drawHud(c);                            /* 最后画：数字压在画面之上 */
}

/* ==========================================================================
   十二、Arduino 入口
   ========================================================================== */

void setup()
{
  Serial.begin(115200);
  buildSinTable();
  nebInit();                     /* 五团云的方位角、相位、种子 */

  for (uint8_t i = 0; i < HUD_LINES; i++) gHudText[i][0] = 0;   /* 首帧前先留空 */

  delay(100);
  panel.begin(24000000UL);       /* 请求 24 MHz，实际落在 18.375 MHz（分频器 BR=1） */
  panel.setContrast(0x7F);

  /* 0xB3：高 4 位微调面板振荡器，低 4 位是分频 D（扫描时钟 = fOSC / (D + 1)）。
     复位值 0x00 就是 D = 0；把振荡器提一档，128 行扫描约 120 Hz，
     这样手机/相机的快门才不容易拍到刷新条纹。 */
  panel.setDisplayClock(0x10);

  /* 遥测时基：LSI 驱动 RTC 当尺子，GTIM3 数 PCLK */
  RTC.begin(RTCClass::CLOCK_LSI);
  RTC.onSecond(onRtcSecond);
  RTC.enableSecondTick();

  Clock.enable(CW_PERIPH_GTIM3);
  CW_GTIM3->CR1 = 0;
  CW_GTIM3->PSC = TEL_PSC;
  CW_GTIM3->ARR = 0xFFFF;
  CW_GTIM3->CNT = 0;
  CW_GTIM3->CR1 = GTIM_CR1_CEN_Msk;

  Temperature.begin(3.3f);       /* 打开 ADC、带隙和温度传感器 */

  hudRefresh();                  /* 首帧之前先把数字准备好 */

  Serial.println("[show] 128x128 4bpp, 147 MHz, SPI 18.375 MHz, 120 Hz scan");
}

void loop()
{
  static uint32_t t0 = 0, frames = 0;
  static uint16_t winFrames[10], winMs[10];   /* 最近十个 100 ms 窗口 */
  static uint8_t  winIdx = 0;

  /* 每 32 帧把静态带也重画一次，防止 GDDRAM 里残留脏位 */
  uint8_t mask = DIRTY_MOVING;
  if ((gFrame & 31) == 0) mask = DIRTY_ALL;

  panel.writeFramebufferMasked(scene, (int32_t)gFrame, mask);
  gFrame++;
  frames++;

  tickSample();                  /* 趁现在把 16 位计数器折进累计值 */

  /* 文字每 100 ms 重画一次，但 FPS 取最近十个窗口的均值：
     这个帧率下单个窗口只有三四帧，末位会按整帧跳。 */
  uint32_t now = millis();
  if (now - t0 >= 100) {
    winFrames[winIdx] = (uint16_t)frames;
    winMs[winIdx]     = (uint16_t)(now - t0);
    winIdx = (uint8_t)((winIdx + 1) % 10);

    uint32_t sf = 0, st = 0;
    for (uint8_t q = 0; q < 10; q++) { sf += winFrames[q]; st += winMs[q]; }
    gFps = (float)sf * 1000.0f / (float)st;    /* st 至少 300，不会除零 */

    frames = 0;
    t0 = now;
    hudRefresh();
  }
}
