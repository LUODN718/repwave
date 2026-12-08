# TM4C123G 简易数字示波器（0 ~ 3.3V 版）

基于 **TI EK-TM4C123GXL LaunchPad（TM4C123GH6PM @ 80 MHz）** 的课程设计固件工程，通过 `inc/board_config.h` 顶部宏开关同时支持：
* **当前测试版（默认启用 `LCD_MODEL_18_ST7735`）**：**1.8 寸 ST7735**（`160×128` 横屏）
* **升级大屏版（注释切换 `LCD_MODEL_28_ST7789`）**：**2.8 寸 ST7789**（`320×240` 横屏）

支持实时时域示波器与 256 点 FFT 频谱仪双模式，全交互采用板载双按键（`SW1/SW2`）+ 1 个旋钮编码器（`B/C/A`）。

---

## 1. 目录结构

```text
TM4C123G_MiniScope/
├── README.md                  # 项目文档、接线总表与 Keil 配置指南
├── inc/
│   ├── board_config.h         # 统一引脚定义与系统参数
│   ├── scope_adc.h            # Timer0A + ADC0(SS3) + uDMA 采集接口
│   ├── scope_dsp.h            # 峰峰值/有效值/测频/软件触发/AUTO 算法接口
│   ├── scope_fft.h            # 256 点实数 FFT 频谱分析与寻峰接口
│   ├── st7735.h               # 1.8寸 ST7735 SPI 驱动接口
│   ├── scope_ui.h             # 示波器 + FFT 频谱仪双界面零闪烁刷新接口
│   ├── scope_input.h          # 板载 SW1/SW2 + 旋钮 (B/C/A) + 状态 LED 接口
│   └── scope_calib_pwm.h      # 1kHz 自检校准方波 + UART0 调试输出接口
└── src/
    ├── main.c                 # 80MHz 系统初始化与 SCOPE/FFT 双模式主循环
    ├── scope_adc.c            # 硬件定时触发 32-bit DMA 采样（最高 400 kSPS）
    ├── scope_dsp.c            # 带滞回触发对齐、多周期中值测频、AUTO 自动量程
    ├── scope_fft.c            # 零依赖 256 点硬件浮点 FFT（去直流+汉宁窗+LIN/dB）
    ├── st7735.c               # 16MHz SSI0 驱动 + 内置 5x7 ASCII 字库
    ├── scope_ui.c             # 192 字节单列零闪烁波形 & 频谱柱状图绘制
    ├── scope_input.c          # PF0 自动解锁 + 短/长按消抖 + 旋钮正交解码
    └── scope_calib_pwm.c      # PB4(M0PWM2) 1kHz 方波 + UART0 摘要打印
```

---

## 2. 硬件接线总表（对齐外壳面板）

| 外壳/面板部件 | 信号脚 | TM4C123G 引脚 | 复用功能 / 说明 |
| :--- | :--- | :--- | :--- |
| **CH1 INPUT (BNC)** | 模拟输入 | **`PE3`** | `AIN0`（必须经 0~3.3V 保护前端接入） |
| **2.8" ST7789 TFT** | `SCL / SCK` | **`PA2`** | `SSI0CLK`（12 MHz 硬件 SPI，320×240 横屏） |
| | `SDA / MOSI` | **`PA5`** | `SSI0TX` |
| | `CS` | **`PA3`** | GPIO 软件片选 |
| | `DC / A0` | **`PA6`** | 数据/命令切换 |
| | `RES / RST` | **`PA7`** | 硬件复位 |
| | `VCC / BL / GND` | `3.3V / 3.3V / GND` | 3.3V 供电（若模块背板带 5V 稳压且偏暗可将 VCC 接 VBUS） |
| **板载按键 × 2** | `SW1` (左键) | **`PF4`** | **按下即切换 `RUN / HOLD`**（无长按，不误触） |
| *(无需外接连线)* | `SW2` (右键) | **`PF0`** | 短按：一键 **`AUTO`**；长按 (0.7s)：切触发沿 `^/v` (示波器) / `LIN-dB` (FFT) |
| **旋钮模块 (B/C/A)** | `VCC / GND` | **`+3.3V / GND`** | ⚠️ 务必接 `3.3V`，不要接 `5V` |
| *(丝印 B、C、A)* | `A` 相 | **`PC4`** | 旋转调节当前选中参数（示波器：Time/Vdiv/Trig；FFT：Span 频宽） |
| | `B` 相 | **`PC5`** | 旋转 B 相（若方向反了，对调 A/B 即可） |
| | `C` 脚 | **`PC6`** | **短按：切换旋钮调哪一项（Time/Vdiv/Trig 或 LIN/dB）；长按(0.7s)：切换【示波器 ↔ FFT 频谱仪】** |
| **板载/面板状态灯** | `LED+` | **`PF3`** | 板载绿灯（RUN 亮，HOLD 亮红灯 `PF1`） |
| **Debug USB 串口** | `RX / TX` | **`PA0 / PA1`** | `UART0` 115200 bps |
| **自检校准方波** | `CAL_1K` | **`PB4`** | `M0PWM2` 输出 1.000 kHz / 3.3V 自检方波 |

> **⚠️ LaunchPad 硬件避坑提醒**：
> 1. **`PC0 ~ PC3`** 为 JTAG/SWD 烧录口，切勿挪用；旋钮用的是连续的 **`PC4 / PC5 / PC6`**，完全避开了烧录口及 `R9/R10` 短接脚。
> 2. 旋钮模块若实际测试发现 **`C` 不是按压键而是公共端 COM**（例如 3 脚编码器直接引出 A/C/B），请将 `C` 接 `GND`，代码中的 `PC4/PC5` 照常解码旋转。

---

## 3. 前端保护小板电路建议（装入底壳 `42 × 26 mm` 位置）

尽管只测 `0 ~ 3.3 V`，仍强烈建议在 BNC 接口与 `PE3` 之间加一级最简保护电路，防止接错电源或静电击穿 ADC：

```text
                       3.3V
                        ▲
                        │ (BAT54S 上管，阴极接 3.3V)
                        ┴
BNC 中心 ──[ R1: 1kΩ ]──┼──[ R2: 100Ω ]──▶ PE3 (AIN0)
                        ┬             │
                        │ (BAT54S 下管)  [ C1: 100pF ] (高频滤波/采样保持缓冲)
                        ▼             │
BNC 屏蔽 ────────────── GND ──────────┴── GND
```

* `R1 = 1 kΩ`：限流保护电阻（就算误接 5V/12V 也能把电流限在几毫安内，保护芯片）。
* `D1/D2 = BAT54S`（双肖特基钳位二极管）：把输入电压安全钳位在 `-0.3V ~ 3.6V` 内。
* `C1 = 100 pF`（可选）：滤除超高频干扰，并为 SAR ADC 采样电容提供瞬态电荷。

---

## 4. Keil MDK 工程搭建步骤

1. **安装依赖**：
   * Keil MDK 5 + Device Pack `Keil::TM4C_DFP`（选择芯片 `TM4C123GH6PM`）。
   * 下载并安装 TI 官方 **TivaWare for C Series**（例如安装到 `C:\ti\TivaWare_C_Series-2.2.0.295`）。
2. **新建 Keil 工程**：
   * 将本目录 `src/*.c` 全部加入工程 Source Group；
   * 加入 TivaWare 的 `driverlib/rvmdk/driverlib.lib` 以及 `startup_rvmdk.S`。
3. **关键编译选项（Options for Target）**：
   * **Target** 页：Floating Point Hardware 选择 **`Single Precision`**（启用 Cortex-M4F 硬件浮点）。
   * **C/C++** 页：
     * 勾选 **`C99 Mode`**（或在 Compiler Version 中选择 AC6 / C99）。
     * Include Paths 添加：`.\inc` 以及 TivaWare 根目录（如 `C:\ti\TivaWare_C_Series-2.2.0.295`）。
     * Define 添加：`PART_TM4C123GH6PM, TARGET_IS_TM4C123_RB1`（若用旧版 TivaWare 2.1，改为 `TARGET_IS_BLIZZARD_RB1`）。
   * **Debug** 页：选择 **`Stellaris ICDI`**。
4. **确认 SysTick 中断向量**：
   Keil 自带的 `startup_TM4C123.s` 默认已将 SysTick 指向 **`SysTick_Handler`**，无需额外修改（ADC DMA 采集已改为轮询 `UDMA_MODE_STOP`，不再依赖 ADC 中断向量名）。若使用的是 TivaWare 原始 `startup_rvmdk.S`，只需把 SysTick Handler 改为 `SysTick_Handler` 即可。

---

## 5. macOS / VS Code 编译与一键烧录（脱离 Keil）

项目根目录已提供 `Makefile`、`gcc/startup_gcc.c`、`gcc/tm4c123g.ld` 以及 `.vscode/` 配置，与 Windows Keil 工程完全兼容共存：

1. **编译**：在项目目录（或 VS Code 终端）直接运行 `make`（或在 VS Code 按 `Cmd+Shift+B`），生成 `build/miniscope.elf` 和 `build/miniscope.bin`。
2. **烧录**：将开发板 **DEBUG USB** 插到 Mac 并把电源开关拨到 `DEBUG` 侧，运行 **`make flash`**（通过 OpenOCD + TI ICDI 自动烧录、校验并复位运行）。
3. **重装/换机拉取 TivaWare**（仅首次）：
   ```bash
   git clone --depth=1 --filter=blob:none --sparse https://github.com/energia/tivac-core.git .tmp && \
   (cd .tmp && git sparse-checkout set system/inc system/driverlib) && \
   mkdir -p tivaware && cp -R .tmp/system/inc .tmp/system/driverlib tivaware/ && rm -rf .tmp
   ```

---

## 6. 上电自检方法

1. 烧录程序后，观察 1.8 寸屏是否出现深蓝灰网格、顶部 `CH1 1.00V 200us/d RUN` 和底部 `Vpp / Freq`。
   * 若颜色红蓝反了（黄色变成青色），改 `src/st7735.c` 里 `0x36` 寄存器的 `0xA0` 为 `0xA8`；
   * 若画面倒置，改为 `0x60` 或 `0x68`；
   * 若屏幕四周有 1~2 像素花边，微调 `ST7735_XSTART` / `ST7735_YSTART`。
2. 用一根杜邦线把 **`PB4`（内置 1 kHz 校准方波）** 连到 **`PE3`**（或 BNC 保护输入端），屏幕上立刻会出现稳定的黄色方波，底部显示约 `Vpp 3.30V`、`F:1.00kHz`。
3. 拧动 EC11 旋钮测试时基缩放，按 `MENU` 切换调 `V/div` 和触发电平，按 `RUN` 测试暂停，按 `AUTO` 测试自动捕获。
