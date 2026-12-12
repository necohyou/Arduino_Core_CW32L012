# SSD1327 — 128×128 四位灰阶 OLED 驱动

随 CW32L012 Arduino core 一起安装的显示驱动，不依赖 u8g2，也不依赖 Adafruit。

## 为什么不是 u8g2

u8g2 的 SSD1327 后端是 1bpp 的：`u8x8_d_ssd1327.c` 里 `u8x8_ssd1327_8to32()` 对每个像素只判
`if (a & 1) v |= 0xf0;`，再高的 `setDrawColor()` 值点亮的像素完全相同，物理上只能出黑白。
本库直接把 4 bit/像素的 GDDRAM 写下去，16 级灰真实可用。

## 内存模型

SSD1327 的显存是 128×128×4 bit = 8 KiB，而这颗 MCU 只有 8 KiB RAM，放不下整帧缓冲。
所以按带（band）渲染：

- 面板切成 **4 条 32 行**的带（`BandHeight = 32`）；
- 驱动持有 **两块 2 KiB 的带缓冲**，一条在画、另一条由 DMA 推给屏，8 KiB 的 SPI 流量藏在绘制时间里；
- 场景回调被调用 **4 次**，每次拿到一块已经裁剪到该带的 `Canvas`，所以照整幅 128×128 画就行，
  落在带外的像素由画布自己丢掉。

```cpp
SSD1327 panel(PA04, PA02, PA03);      // CS, DC, RST

static void scene(Canvas &c, int32_t frame) {
  c.clear(Gray4(0));
  c.fillRect(10, 10, 40, 20, Gray4(9));        // 带外部分自动裁掉
  c.aaLine(0, 0, 127, 127, 1, Gray4(15));
}

void setup() {
  panel.begin(24000000UL);             // 请求 24 MHz，实际由 core 分频到 18.375 MHz
  panel.setContrast(0x7F);
  panel.setDisplayClock(0x10);         // 0xB3：128 行扫描约 120 Hz
}

void loop() {
  panel.writeFramebuffer(scene, 0);                          // 整帧
  // 或者只重画变化的带（bit n = 第 n 条带）：
  // panel.writeFramebufferMasked(scene, 0, 0x0F);
}
```

## API

| 成员 | 说明 |
| --- | --- |
| `begin(spiHz)` | 硬复位 + 初始化；`spiHz` 是 SCK 请求值，core 取不超过它的最快分频（上限 24 MHz） |
| `writeFramebuffer(fn, arg)` | 画一帧：回调跑 4 遍，一次一条带，逐带推给屏 |
| `writeFramebufferMasked(fn, arg, mask)` | 脏带更新：只画 `mask` 里置位的带，其余保持 GDDRAM 内容，省渲染也省传输 |
| `clear(gray)` | 整屏填一档灰（内部就是一次 `writeFramebuffer`） |
| `setContrast(0..255)` | 对比度（0x81） |
| `displayOn(bool)` / `allOn(bool)` | 开关显示（0xAF/0xAE）、忽略显存全亮（0xA5/0xA6） |
| `setDisplayClock(v)` | 0xB3：高 4 位调面板振荡器，低 4 位是扫描分频 |
| `setRemap(v)` / `setBoostConverter(bool)` / `setMux(mux, offset)` | 0xA0 扫描方向、0xB5 电荷泵、0xA8+0xA2 行数 |
| `writeFramebufferMode / writeRowByRow / demoFill / demoRow` | 调试用：换一种写入时序、逐行寻址、直接灌 GDDRAM |

灰阶取值 0（黑）..15（白），内部 `& 0x0F`。

## 事务模型（这块模组的关键）

模组在 **CS 下降沿附近锁存 D/C#**，不是每个字节都看。所以一次 CS 脉冲只能做一件事：

```
DC=0 → CS↓ → 命令 → CS↑        DC=1 → CS↓ → 数据 → CS↑
```

库里对应 `beginCmd() / beginData() / endTx()`，并在 D/C 变化和 CS 下降沿之间留 1 µs 建立时间。
曾经"命令都收到了但屏幕就是不出图"，根因就是拉低 CS 之后又改了 D/C（用 RP2040 做对照实验定位）。

## 示例

- `examples/ssd1327_show` — 16 灰阶演示：五团自旋星云、十几个抗锯齿图元、五路实时遥测（FPS/温度/主频/SPI/电压）
- `examples/ssd1327_animation` — 从 RP2040/embassy 的 Rust 动画移植：背景换灰、参考色块、弹跳球、滑动三角
- `examples/ssd1327_testcard` — 静态测试卡：16 级灰竖条 + 色块 + 圆环，最快确认接线与灰阶

## 接线

| 屏 | 板 |
| --- | --- |
| SCK | PA05（SPI1 默认） |
| MOSI/SDA | PA07 |
| CS | PA04 |
| DC | PA02 |
| RST | PA03 |
| VCC | 3V3 |
| GND | GND |

MISO 不接。编译时需要在 Tools 里打开 SPI1：`clock=147m, spi1=on`。
这块 1.5 寸模组是**外置升压**的，库里仍然会发 0xB5 0x03 打开电荷泵，对自带升压的模组无害。

## 已知边界

- 只支持 128×128 面板；96×96 要改 `0xA8` mux 和窗口范围。
- 不带字库，要显示文字请自己按 `pixel()` 画点，或者参考 `ssd1327_show` 里的 25 字形子集做法。
- 带缓冲与屏幕是"发完即弃"的关系，不要指望读回上一帧；需要保留的画面自己再画一遍。
