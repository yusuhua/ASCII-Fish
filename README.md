# 重要声明
本项目fork自ByCoCandy的优秀项目 [ASCII-Fish](https://github.com/ByCoCandy/ASCII-Fish) ，请大家支持原作者~！

<p align="center">
  <img src="https://github.com/yusuhua/ASCII-Fish/blob/main/docs/screenshots/doc.jpg" alt="doc" width="200"/>
</p>

本人只是使用Copilot适配了 [LilgGo T-CameraPlus-S3](https://github.com/Xinyuan-LilyGO/T-CameraPlus-S3) V1.1开发板，与此配置相同的开发板理论上也是支持的。

***持有相同设备的朋友，如果不想编译，可以直接参考firmware文件夹中flash_args文件的信息，使用我编译好的.bin文件直接烧录~！***

## 支持内容
- 按下自定义KEY键，自动往鱼缸顶部中间位置撒鱼食
- 点击触摸屏，溅起水花泡泡并惊吓附近鱼群冲刺
- 用手滑动触摸屏，会修剪水草


# ASCII-Fish

> **ESP32-S3（16 MB Flash + 8 MB QSPI PSRAM）+ 1.3" 240×240 IPS (`ST7789V`) + 45° 分光棱镜 · 开源纯整数 ASCII 霓虹海洋水族箱**<br>
> **Open-source pure-integer, zero-heap ASCII Ocean Aquarium firmware for ESP32-S3 with 16 MB Flash and 8 MB QSPI PSRAM.**

![MCU](https://img.shields.io/badge/MCU-ESP32--S3-00B4D8?style=flat-square)
![ESP-IDF](https://img.shields.io/badge/ESP--IDF-v5.5%2B-2EA043?style=flat-square)
![Footprint](https://img.shields.io/badge/Engine%20RAM-2.8%20KB-F59E0B?style=flat-square)
![Math](https://img.shields.io/badge/Float-0%20(Pure%20Int)-8B5CF6?style=flat-square)
![License](https://img.shields.io/badge/License-MIT-blue?style=flat-square)

---

## 实机引擎渲染截屏 · Screenshots

> 以下截屏全部由 `components/ascii_ocean` 引擎真实帧原生导出（240×240 → 480×480 2× 像素级无损放大）。在 45° 半透分光棱镜下，纯黑 `#000000` 背景完全隐形透光，所有高明度字符与光晕悬浮于水晶中央。

| 默认 ASCII 海域全景 (`Ocean Hero`) | 投喂、`*munch*` 霓虹浮字与泡泡串 (`Feeding`) |
| :---: | :---: |
| ![ASCII Ocean Hero](docs/screenshots/01_ocean_hero.png) | ![Feeding & Munch](docs/screenshots/02_feeding_action.png) |

| 经典青蓝微光 `><(((o>` 棱镜独游 (`Prism Solo`) | 多物种 × 多成长阶段群游 (`Species School`) |
| :---: | :---: |
| ![Luminous Glow Fish](docs/screenshots/03_glow_fish_prism.png) | ![Multi-Species School](docs/screenshots/04_species_school.png) |

---

## 核心特性 · Features

- **45° 分光棱镜光学特调**：全屏纯黑 `#000000` 透明背景 + 高明度霓虹配色；内置低压 `1.3" IPS ST7789V` 实机校准寄存器表（`VCOM=0x20`, `VRHS=0x0B`, `Gamma 2.2`, `CACE=0x00`），黑底纯净不发灰、亮色不削顶。
- **经典青蓝发光鱼 `><(((o>` / `<o)))><`**：双 Pass 渲染（Gamma-2.2 可见 0.25 Hz 呼吸青蓝光晕 + 高亮冰青内芯），搭配全身正弦波浪游动、眨眼与连续发光泡泡串。
- **4 种多阶段彩色 ASCII 鱼类**：金鱼 (`Goldfish`)、小丑鱼 (`Clownfish`)、翠鲈鱼 (`Bass`)、飞鱼 (`FlyingFish`)，每种均含 **幼体 / 成体 / 终极态** 三套 2× 字符画与左右精确镜像，具备群游避让、小丑鱼依恋海草、飞鱼展翼、戳水惊吓冲刺、鱼嘴锚定追粮、偶发 `*munch*` 霓虹彩蛋。
- **10 列动态摇曳 & 可修剪 ASCII 海草**：随波浪平滑摇摆、缓慢生长、支持修剪并飘落绿叶，底部点缀暖色贝壳砂砾（`. : , o @`）。
- **零堆分配 · 零浮点 · 极低资源占用**：
  - 核心引擎 `components/ascii_ocean` 仅占 **`2.8 KB` RAM / `34 KB` Flash**，**零 ESP-IDF / FreeRTOS 依赖**，可轻松移植到任意 MCU、STM32、RP2040 或桌面端。
  - 双缓冲零拷贝 SPI DMA 条带刷新（`2 × 240 × 16 × 2 B` @ `40 MHz`）+ 增量脏条带/脏列裁剪，实测 600 帧增量渲染与全帧 **0 像素偏差**，稳定 30 FPS。

---

## 硬件清单与接线 · Hardware & Pinout

### 推荐硬件（BOM）
- **主控**：`ESP32-S3`（16 MB Flash, 8 MB QSPI PSRAM, 240 MHz）
- **屏幕**：`1.3" 240×240 IPS TFT`（`ST7789V`, 12Pin / 7Pin SPI 接口）
- **光学件**：45° 半透反射分光棱镜方块（如 4cm 棱镜壳体）

### SPI 接线表（ESP32-S3）

| 屏幕信号 | ESP32-S3 GPIO | 说明 |
| :--- | :--- | :--- |
| `VCC` | `3V3` | 3.3V 供电 |
| `GND` | `GND` | 共地 |
| `SCLK / SCL` | `GPIO36` | SPI2 时钟 |
| `MOSI / SDA` | `GPIO35` | SPI2 数据 |
| `CS` | `GPIO34` | 片选 |
| `DC` | `GPIO45` | 数据/命令切换 |
| `RST / RES` | `GPIO33` | 低有效硬件复位 |
| `BLK / BL` | `GPIO46` | 软件拉高点亮；GPIO46 是启动绑带脚，背光电路不可干扰复位采样 |
| `FEED` | `GPIO17` | 自定义按键，按键另一端接 GND（内部上拉、按下有效低） |
| `TOUCH SDA` | `GPIO1` | CST816S I²C 数据 |
| `TOUCH SCL` | `GPIO2` | CST816S I²C 时钟 |
| `TOUCH RST` | `GPIO48` | CST816S 低有效复位 |
| `TOUCH INT` | `GPIO47` | CST816S 低有效中断 |

> 使用 QSPI PSRAM 配置，避免 OPI PSRAM 对 GPIO33–37 的占用。请确认具体模组的 QSPI PSRAM 接线未占用上述显示引脚。GPIO45/46 是启动绑带脚，外接屏幕电路不可在复位采样时强制其电平。

> 引脚可在 [af_board.h](components/af_display/include/af_board.h) 中按需修改。

### 分光棱镜偏振与方向预设（`orient <0..7>`）
LCD 出射光为线偏振光，以 45° 射向分光镜斜面时容易触发布儒斯特角偏振消光。**屏幕默认从之前的 `ROT_90` 方向再逆时针旋转 90°（`AF_ORIENT_NORMAL = 3`）。**<br>
驱动内置全部 8 档方向与 `ST7789V` `240×320` 内部显存 `gap=80` 精确补偿，可通过串口 `orient <0..7>` 实时切换并持久化至 NVS：

| 值 | 枚举名 | 说明 | `MADCTL` & 偏移 |
|---:|---|---|---|
| `0` | `AF_ORIENT_ROT_180` | 180° 倒装 | `MX=1, MY=1, MV=0, gap=(0, 80)` |
| `1` | `AF_ORIENT_PRISM_Y` | 上下镜像 | `MX=0, MY=1, MV=0, gap=(0, 80)` |
| `2` | `AF_ORIENT_PRISM_X` | 左右镜像 | `MX=1, MY=0, MV=0, gap=(0, 0)` |
| **`3`** | **`AF_ORIENT_NORMAL`** | **默认：从之前的 ROT_90 方向再逆时针旋转 90°** | `MX=0, MY=0, MV=0, gap=(0, 0)` |
| `4` | `AF_ORIENT_ROT_90` | 90° 顺时针 | `MX=1, MY=0, MV=1, gap=(0, 0)` |
| `5` | `AF_ORIENT_ROT_270` | 90° 逆时针 | `MX=0, MY=1, MV=1, gap=(80, 0)` |
| `6` | `AF_ORIENT_PRISM_90_Y` | 90° + 上下镜像 | `MX=0, MY=0, MV=1, gap=(0, 0)` |
| `7` | `AF_ORIENT_PRISM_90_X` | 90° + 左右镜像 | `MX=1, MY=1, MV=1, gap=(80, 0)` |

---

## 快速编译与烧录 · Build & Flash

依赖：**ESP-IDF v5.5+**（已在 `v5.5.4` 实测 `-Wall -Wextra -Werror` 零告警通过）。

```bash
git clone https://github.com/ByCoCandy/ASCII-Fish.git
cd ASCII-Fish

# 设置目标芯片并编译
idf.py set-target esp32s3
idf.py build

# 烧录并打开串口交互监视器（替换为你的串口号，如 /dev/ttyACM0 或 COM4）
idf.py -p /dev/ttyACM0 flash monitor
```

如果使用 **WSL 编译 + Windows 烧录**：
```bash
bash build.sh <你的Windows用户名>
```
脚本会自动生成整片 16MB 合并镜像 `main.bin` 与 App 镜像 `ascii-fish.bin` 并输出到桌面目录。

---

## USB 串口交互指令 · Interactive Serial Console

默认开启 `CONFIG_AF_DEBUG_SERIAL=y`（可在 `idf.py menuconfig` → `ASCII Fish Configuration` 中关闭以获得完全静默固件）。连接板载 USB Serial JTAG（115200）后直接输入指令体验互动：

| 指令 | 作用 |
| :--- | :--- |
| `help` | 显示全部指令帮助 |
| `feed [x] [y]` | 投放金黄色 ASCII 鱼粮（`*`），鱼群会主动寻食并偶发 `*munch*` |
| `poke [x] [y]` | 戳水面，溅起水花泡泡并惊吓附近鱼群冲刺 |
| `trim [x] [y] [r]` | 修剪摇曳的 ASCII 海草，飘落绿色字符碎叶 |
| `spawn <0..4> [1..3]` | 投放新鱼：`0=发光鱼, 1=金鱼, 2=小丑鱼, 3=鲈鱼, 4=飞鱼`；阶段 `1=幼体, 2=成体, 3=终极态` |
| `orient <0..7>` | 实时切换屏幕/棱镜方向并保存至 NVS |
| `pause` | 暂停 / 恢复仿真 |
| `reset` | 重置为默认海域与鱼群 |
| `stats` | 打印帧耗时、DMA 等待微秒数、实体数量与剩余堆内存 |

自定义按键接到 `GPIO17` 与 GND；每次按下（消抖后）会在屏幕顶端中央投放 3 粒鱼食。

CST816S 触摸屏通过 I²C 接到 `GPIO1/2`，复位与中断分别接 `GPIO48/47`。轻点会戳水并惊吓附近鱼群；拖动会沿轨迹修剪水草。

---

## 项目结构与跨平台移植 · Project Layout & Porting

```text
ASCII-Fish/
├── components/
│   ├── af_display/          # 纯 ISO C11 · ST7789V 240x240 双缓冲条带 DMA 驱动
│   │   ├── include/
│   │   │   ├── af_board.h   # 引脚、分辨率与 8 档棱镜方向定义
│   │   │   └── af_display.h # 零拷贝条带提交接口
│   │   ├── af_panel_st7789.c
│   │   └── af_display.c
│   └── ascii_ocean/         # ★ 零 OS 依赖的纯 C++17 ASCII 海洋核心引擎
│       ├── include/ascii_ocean/
│       │   ├── math.hpp     # 定点三角函数 / atan2 / XorShift32
│       │   ├── types.hpp    # 物理微米几何、物种枚举、增量脏区追踪器
│       │   └── ocean_world.hpp
│       └── src/
│           ├── draw_5x7.hpp # 纯整数 RGB565、Gamma-2.2 加法光晕混合、5x7 字库
│           ├── kelp_field.cpp
│           ├── fish_renderer.cpp
│           └── ocean_world.cpp
├── main/
│   ├── main.cpp             # 30 FPS 主循环、触摸手势、NVS 方向保存与串口 CLI
│   ├── idf_component.yml    # CST816S 触摸驱动依赖
│   └── Kconfig.projbuild
├── docs/screenshots/        # 引擎原生渲染展示图
├── partitions.csv           # 16MB 简洁分区表
├── sdkconfig.defaults       # ESP32-S3 240MHz + 8MB QSPI PSRAM + SPI DMA 配置
└── build.sh
```

### 移植 `ascii_ocean` 到其他平台（STM32 / RP2040 / SDL / WebAssembly）
`components/ascii_ocean/` 不包含任何 ESP-IDF 或 RTOS 头文件，且禁用异常与 RTTI（`-fno-exceptions -fno-rtti`）。只需在宿主循环中调用 3 个函数即可接入任意 RGB565 屏幕或帧缓冲：

```cpp
#include "ascii_ocean/ocean_world.hpp"

static ascii_ocean::AsciiOceanWorld g_ocean;
static uint16_t s_strip_a[240 * 16];
static uint16_t s_strip_b[240 * 16];

// 1. 初始化（big_endian_rgb565: SPI 屏幕传 true，小端内存缓冲传 false）
g_ocean.init(ascii_ocean::BoardGeometry::default_240x240(), 0x12345678u, true);

// 2. 每帧（建议 30 FPS）推演并按脏条带渲染输出
g_ocean.step_frame();
g_ocean.render_frame(s_strip_a, s_strip_b, my_lcd_draw_rect_cb, nullptr);
```

---

## 实测资源占用 · Footprint (ESP32-S3, ESP-IDF v5.5.4)

| 指标 | 实测值 | 说明 |
| :--- | ---: | :--- |
| **App 固件体积** | `258.8 KB` | App 分区现为约 `15.9 MB` |
| **`ascii_ocean` 引擎代码** | `34.1 KB` | 纯整数核心 + 5 种鱼 + 海草 + 泡泡 + 5×7 字库 |
| **`sizeof(AsciiOceanWorld)`** | `2,880 B` | 零动态堆分配，全静态对象池 |
| **整机静态 D/IRAM 占用** | `77.1 KB` | 剩余约 **`244 KB`** 可用内存，留足二次开发（Wi-Fi/BLE/传感器）空间 |

---

## License

本项目采用 [MIT License](LICENSE) 开源，欢迎 Fork、二次开发与移植到更多有趣的小屏幕和棱镜硬件上。
