# ssd1327_show

CW32L012 上跑的一块 1.5 寸 128×128 **16 灰阶** OLED 演示：五团会自旋、从屏幕中心向外飘的星云，
外加七八个抗锯齿几何体，最后在画面上叠五路实时遥测（FPS / 温度 / CPU 主频 / SPI 频率 / 电压）。

整幅画面从不整帧缓存：面板切成 4 条 32 行的 band，驱动只持有两块 2 KiB 的 band 缓冲（共 4 KiB），
画一条、DMA 发上一条，8 KiB 的 GDDRAM 流量完全藏在绘制时间里。

```
flash 37 304 B / 65 024 B (57%)
RAM    4 784 B /  8 192 B (58%)
帧率   30 ~ 34 fps @ 147 MHz，SPI 18.375 MHz，面板扫描 120 Hz
```

## 硬件

| 项目 | 参数 |
| --- | --- |
| MCU | CW32L012，147 MHz（PCLK 73.5 MHz），FLASH 64 KB / RAM 8 KB |
| 屏 | Futaba **ELW1501AAR**，1.5"，128×128，SSD1327，4 线 SPI，**外置升压电路** |
| 灰度 | 4 bpp，16 级 |

| 信号 | 引脚 |
| --- | --- |
| CS | PA04 |
| DC | PA02 |
| RST | PA03 |
| SCK | PA05 |
| MOSI | PA07 |

### 这块模组的一个坑（重要）

SSD1327 本体在 **CS 下降沿附近锁存 D/C#**，不是每个字节都看。所以不能"拉低 CS 后先发命令再发数据"，
必须一次 CS 脉冲只做一件事：

```
DC=0 → CS↓ → 命令 → CS↑        DC=1 → CS↓ → 数据 → CS↑
```

驱动里对应 `beginCmd() / beginData() / endTx()` 事务模型，并在 DC 变化与 CS 下降沿之间留 1 µs 建立时间。
早期"命令生效但屏幕不出图"就是这个原因（用 RP2040 做对照实验定位到的）。

## 编译与烧录

```bash
arduino-cli compile \
  --fqbn 'WHXY:CW32L012:generic:opt=o2,clock=147m,spi1=on' \
  --build-path build ssd1327_show
```

- **`opt=o2` 必须显式给**：板子默认 `-Oz`，只有 ~35 fps；`-O2` 是当前性能点，`-O3` 会到 92% flash，不划算。
- `clock=147m` 决定 PCLK = 73.5 MHz，SPI 分频 BR=1 得到 **18.375 MHz**（`d.begin(24000000UL)` 只是"尽量快"的请求值，实际由分频器决定）。

烧录两条路：

1. IDE 直接 Upload（板级菜单里选 J-Link / DAPLink，随插随用）。
2. J-Link Commander（快，本工程一直用这个）：

```
device CW32L012
si SWD
speed 2000
connect
r
h
loadbin "ssd1327_show.ino.bin" 0x00000000
r
g
exit
```

J-Link 官方器件库里没有 CW32，需要在 `%APPDATA%\SEGGER\JLinkDevices\WHXY\` 放一份
`CW32L012.xml`（Core = Cortex-M0，WorkRAM 0x20000000/0x2000，Flash 0x0/0x10000，
Loader 指向 core 里的 `FlashCW32L012.FLM`）。日志里那句 `Error: CPU is not halted` 不影响烧录。

## 代码结构

依赖都在 core 的 `libraries/` 下，和 sketch 一起构成全部实现：

| 位置 | 作用 |
| --- | --- |
| `libraries/SSD1327` | 4 bpp 分带驱动：4×32 行、双 bank 乒乓、`writeFramebufferMasked()` 脏带掩码、CS/DC 事务 |
| `libraries/EGFX` | 画布（band 偏移 + 裁剪）与抗锯齿原语：`aaLine / aaSpan / aaDisc / aaRing / blend / pixelContrast` |
| `libraries/SPI` | `write()` 突发 + `writeDma()` 单次 DMA（含中断回退） |
| `ssd1327_show.ino` | 场景、星云、HUD 字体、遥测 |

绘制模型：`writeFramebufferMasked(scene, frame, mask)` 会**按 band 调用 `scene()` 四次**，每次给一块
已经裁到该 band 的画布。所以 `scene()` 里就按整幅 128×128 画，落到 band 外的像素由画布直接丢弃。

### sketch 内的段落

`ssd1327_show.ino` 按注释里的十二个编号段落顺序展开，想找哪块直接搜编号：

| 段落 | 内容 |
| --- | --- |
| 一 | 可调参数：引脚、脏带掩码、HUD 版式、星云数量、频率测量的预分频 |
| 二 | 全局对象与状态：`panel`、帧号、帧率、五行文字缓冲 |
| 三 | 数学基础：Q7 正弦表、`mulQ7()`、`hash8()` |
| 四 | 画布辅助：`bandHit()`，判断要不要画 |
| 五 | 带灰度渐变的扫描线多边形填充 |
| 六 | 静态底纹：边框、四角、暗星、灰阶条 |
| 七 | 星云：参数结构、臂亮度表、抖动表、`drawNebula()` / `drawNebulae()` |
| 八 | 场景元素：星流、扫掠、李萨如、隧道、玫瑰线、核心、粒子、三角、齿轮、螺线 |
| 九 | 遥测采集：RTC + GTIM3 实测主频 |
| 十 | 遥测文字：字体表、`putChar()`、`drawHud()`、数字格式化、`hudRefresh()` |
| 十一 | 场景合成 `scene()`：从后往前叠的顺序都在这一个函数里 |
| 十二 | `setup()` / `loop()` |

### 星云怎么画的

目标是"一团会转的星尘"，而不是两条亮臂或一个带硬边的圆：

- 点按半径分布，但**角度用 hash 打散**，不落在等间距的圆环上（等间距会在 16 级灰阶上画出同心环，
  看着就是硬边）。
- 亮度核心 10 级线性衰减到边缘 2 级，再叠 ±3 级随机团块噪声与抖动，打碎等值线。
- 按旋臂权重做概率剔除（约 45% 的点被丢），旋臂只剩"疏密差"。
- 外圈 1.5R 处撒 1 级灰的稀疏尘埃，让边界溶进背景；中心补一个 5 px 亮核。
- 每环 `twist = r * 18` 的差速自旋，整团转起来。

### HUD

- 字体：**Ark Pixel 10px proportional**（SIL OFL 1.1），只取了用到的 25 个字形
  （`0-9 . 空格 C F M P S T V I z H - ℃ U`），`struct HudGlyph { adv, row[12] }`，共 650 B flash。
- 文字逆时针旋转 90° 绘制，直接叠在画面上：用 `pixelContrast()` 按底下的亮度决定黑字还是白字，
  没有底板、没有边框。
- 每 100 ms 重画一次；FPS 取最近 10 个 100 ms 窗口的均值（单窗口只有三四帧，末位会跳）。
- 温度与 VDDA 每秒采一次（一次转换要 1 ms 以上），两个频率每 100 ms 更新（直接从寄存器算）。
- 温度用内部传感器，电压用 `Temperature.readVdda()`（顺便回填给传感器做校准）。
- **主频是量出来的**：RTC 走 LSI 出 1 Hz 中断，GTIM3 以 PCLK/512 计数，两次中断之间的计数值反算 PCLK。

## 想改哪里

| 想要 | 改这里 |
| --- | --- |
| 星云更多/更少、更大 | `NEB_COUNT`、`nebInit()`、`drawNebulae()` 里的 `R = 10 + (d >> 4)` |
| 星云更浓/更淡 | `drawNebula()` 里 `v0` 的分子（160 / 140）与 `n = 3 + 6 * r` 的密度 |
| 文字换位置 | `HUD_X / HUD_Y / HUD_LH` |
| 面板扫描率 | `d.setDisplayClock(0x10)`（0xB3，高 4 位调振荡器，低 4 位是分频 D） |
| SPI 更快/更慢 | `d.begin(...)` 的请求值与 core 的分频表（BR） |
| 让某个 band 不动 | `DIRTY_MOVING` 里清掉对应 bit（省一次渲染 + 2 KiB 传输） |

## 已知现象

- **复位后头几秒** CPU 主频读数会很荒谬（例如 107.0000 / 12.9802 MHz）——LSI 与 RTC 还没稳住，
  一秒之后自然回到 146.5 MHz 附近。用 SWD 回读帧缓冲时读到的就是这种瞬态值，不是 bug。
- 用相机拍屏幕能拍到扫描条纹，肉眼看不到（120 Hz 扫描 vs 相机快门）。
- 这块屏没有硬件清屏，`clear()` 也是一次 band 渲染，不额外走 SPI。

## 为什么不用现成库

- **Adafruit_SSD1327**：能跑，但 `begin()` 要 malloc 8 192 B 的整帧缓冲，而 CW32L012 的堆只有
  ~6 KB，直接出局。
- **u8g2**：它给 SSD1327 的驱动是纯 1 bpp 的，16 级灰阶用不上。

所以灰阶驱动是自己写的：分带 + 双 bank + DMA，4 KiB 就能跑满屏动画。

## 许可

- 代码随 `Arduino_Core_CW32L012` 仓库发布，许可证见仓库根目录。
- 字体子集来自 [Ark Pixel Font](https://ark-pixel-font.takwolf.com/)（SIL Open Font License 1.1）。
