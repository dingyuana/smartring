# 任务 10 · emWin 手环主界面（FSMC / ILI9341 / FreeRTOS GUI 任务）

> 课时：3 课时（135 min）——从「数据上报到串口」升级为「数据上屏 + 人机交互」
> 工程：`projects/task10-emwin-smartband-ui/`
> hex：`projects/task10-emwin-smartband-ui/Output/Task10_EmWinSmartBandUI.hex`（159687 B，BUILD `PORTRAIT 240x320`）
> 前置：任务 9（FreeRTOS 多任务并行）、任务 8（DHT11）、任务 6（USART1）
> 复用卡片：`kp-stm32-fsmc-lcd`（FSMC 映射 ILI9341）、`kp-stm32-gui-heap`（GUI_NUMBYTES）、`kp-stm32-gui-timer`（GUI 时基）
> 素材来源：`D:/DY/stm32/例程/4-emwin例程/7.STM32-ISO-MINI_emWin_Basic`（STemWin v5.22 + ILI9341 驱动）

---

## 0. 本章定位：让数据「看得见」

任务 9 里温湿度只从串口 `printf` 出来——必须开串口助手才能看。真实手环不可能带串口线，必须有屏幕。本章做三件事：

1. 用 **FSMC** 把 ILI9341 并口屏接到 STM32，像访问内存一样写显存；
2. 移植 **STemWin v5.22**（OS 版），让 GUI 库跑在 FreeRTOS 上；
3. 加第 6 个任务 **GUI_Task**，把任务 9 的温湿度数据画成手环主界面，按键切页。

> 板书第一句：**前面九个任务，手环是"哑巴"；从本章起，它有了脸。**

---

## 1. 任务目标与验收现象

| 项 | 内容 |
|---|---|
| 屏幕 | ILI9341，物理 320×240，但 emWin 按**竖屏 240×320** 驱动（宽度宏 240 / 高度宏 320，`Orientation=GUI_MIRROR_Y\|GUI_MIRROR_X`），RGB565，FSMC Bank1 NORSRAM1 并口（16 位）。GUI 坐标系必须按 240×320 写，详见下方「方向不匹配」 |
| GUI 库 | STemWin v5.22 **OS 版** `STemWin522_CM3_OS_Keil.lib` |
| 任务数 | **6 个业务任务**（任务9 的 5 个 + GUI_Task）+ 启动任务 + Idle |
| 通信 | 4 个队列（key/dht/beep/**gui**）+ 1 个互斥量 |
| 现象 | 上屏 2 秒后显示「Smart Band - Task10」标题 + 温湿度 + 运行秒数；KEY1/KEY2 切到 About 页再切回；串口每 2 秒仍上报温湿度、打字仍回显 |
| 编译 | 0 Error / 0 Warning；hex 已生成 |
| 硬件 | 3.2 寸电阻屏插在指南者上（本任务只用显示，触摸留任务 11） |

---

## 2. 四个 STEP（教学节奏）

### STEP 1 · FSMC 点亮 ILI9341（约 25 min）

**核心概念**：FSMC（Flexible Static Memory Controller）把外部并口设备映射成内存地址。ILI9341 的 8080 并口时序被 FSMC 的 NOR 模式 B 模拟，CPU 写一条地址就送出一批像素。

| 地址 | 意义 |
|---|---|
| `0x60000000` | 写命令（ILI9341 REG） |
| `0x60020000` | 写数据/显存（ILI9341 RAM） |

- A16（PD11）接 LCD 的 DC 脚 → 地址线区分命令/数据；
- NE1（PD7）片选，NOE/NWE（PD4/PD5）读写控制；
- 16 位数据线：PD0/1/8/9/10/14/15 + PE7~PE15；
- RST=PE1，背光 BK=PD12（**低电平点亮**）。

复用 `kp-stm32-fsmc-lcd` 卡片。验收：纯色填充红/绿/蓝/白全屏正确。

**库变化**：新增 `stm32f10x_fsmc.c`（ST 官方 FWlib）——这是本任务**唯一新增的标准库文件**。

### STEP 2 · STemWin 库接入 + GUI_Init（约 35 min）

**三个必踩的坑**（板书重点）：

| # | 坑 | 正解 |
|---|---|---|
| 1 | STemWin 库有 ST 芯片自检，不开 CRC 时钟会卡死 | `RCC_AHBPeriphClockCmd(RCC_AHBPeriph_CRC, ENABLE)` 放在 `GUI_Init()` **之前** |
| 2 | `GUIConf.c` 默认 `GUI_NUMBYTES = 0x200000`（2MB）远超 F103 的 64KB SRAM | 改成 `(1024*32)`，即 32KB 静态数组 |
| 3 | `GUI_X_FreeRTOS.c` 调用 `xTaskGetTickCount()`，任务9 配置里没开这个可选函数 | `FreeRTOSConfig.h` 加 `#define INCLUDE_xTaskGetTickCount 1` |

**OS 版适配三件套**：

| 文件 | 作用 |
|---|---|
| `GUI_X_FreeRTOS.c` | 把 emWin 的 `GUI_X_Delay()` 映射到 `vTaskDelay()`，`GUI_X_GetTime()` 映射到 `xTaskGetTickCount()`；用 mutex 实现 `GUI_X_Lock/Unlock` |
| `GUIConf.h` | `#ifdef OS_SUPPORT` → `GUI_OS=1`，打开多任务支持；Keil Define 里必须加 `OS_SUPPORT` |
| `LCDConf_FlexColor_Template.c` | 实现 `LCD_X_Config()` 挂 FLEXCOLOR 驱动 + `LCD_X_DisplayDriver()` 在 `LCD_X_INITCONTROLLER` 时回调 `ILI9341_Init()` |

> 关键认知：`GUI_Init()` 会间接调用 `GUI_X_InitOS()`（内部建 mutex）和 `GUI_X_Delay()`（内部 `vTaskDelay`），**必须在调度器启动之后**调用——所以放在 `GUI_Task` 开头，不能放 `BSP_Init()`。

### STEP 3 · GUI 任务 + 温湿度上屏（约 40 min）

任务 9 的 5 个业务任务**零改动**，只新增单向数据流：

```
DHT11_Task ─┬─→ g_dht_queue ─→ Uart_Task   （串口上报，任务9 原有）
            └─→ g_gui_queue  ─→ GUI_Task    （上屏，本章新增）

Key_Task   ─┬─→ g_beep_queue ─→ Beep_Task  （任务9 原有）
            └─→ g_gui_queue  ─→ GUI_Task    （切页，本章新增）
```

`GuiMsg_t` 用 `type` 字段区分 DHT11 数据（type=0）和按键（type=1），一个队列两种消息。GUI_Task 非阻塞收空队列后，每 200ms 重绘一次：

```c
GUI_SetBkColor(GUI_BLACK); GUI_Clear();
GUI_SetFont(&GUI_Font16_ASCII);
GUI_DispStringAt("Smart Band - Task10", 10, 10);
GUI_DispDecAt((int)s_temp, 90, 50, 3);
GUI_Delay(200);   /* 走 GUI_X_Delay → vTaskDelay，主动让出 CPU */
```

> 为什么 GUI 独占：OS 版库虽然内部有 Lock/Unlock，多任务都能调 GUI API；但本章**刻意只让 GUI_Task 一个任务碰 GUI**——单线程顺序绘制不会出现「半屏新旧混杂」，也让学生看清生产者-消费者边界。

### STEP 4 · 按键切页（约 15 min）

KEY1/KEY2 经 `g_key_queue` → `Key_Task` 转发 `g_gui_queue` → GUI_Task 里 `s_page = s_page ? 0 : 1` 切主界面/About 页。**ISR 仍然只做 `xQueueSendFromISR`**，不碰 GUI。

---

## 3. 内存账：64KB SRAM 怎么塞下 RTOS + GUI（★ 硬约束）

任务 9 实测 `Total RW = 37.89KB`（其中 FreeRTOS heap 36KB）。emWin 的 `GUI_NUMBYTES` 是**静态数组**，不占 RTOS heap——两者相加必须小于 64KB：

| 项 | 任务9 原值 | 任务10 调整 | 依据 |
|---|---|---|---|
| FreeRTOS heap | 36KB | **20KB** | 6 任务栈合计约 8KB + 4 队列 + mutex，20KB 够 |
| emWin GUI 堆 | — | **32KB** | 知识库卡片 `kp-stm32-gui-heap` 推荐值 |
| 其余 RW/ZI | ~1.9KB | ~2.1KB | 全局变量、栈 |
| **合计** | 37.89KB | **54.78KB** | 实测 `RW-data=576, ZI-data=55520` → 54.78KB，余量 9.2KB |

> 不调这两个数直接加 emWin，链接器会报 SRAM 溢出；堆太小则控件创建失败/花屏。这是本章最硬的工程约束，必须先算账再写代码。

---

## 4. 库变化对比（相对任务 9，★ 每章必做）

| 分组 | 任务9 | 任务10 | 变化 |
|---|---|---|---|
| `STARTUP` | 1 个 | 1 个 | 无 |
| `CMSIS` | 5 个 | 5 个 | 无 |
| `FWLB` | 5 个（misc/gpio/rcc/exti/usart） | **6 个** | **+ `stm32f10x_fsmc.c`：FSMC 初始化/时序配置，驱动 ILI9341 并口屏** |
| `USER` | 13 个 | **15 个** | + `bsp_ili9341_lcd.c`（自写 LCD 驱动）；+ `app_gui.c`（自写 GUI 任务） |
| `FreeRTOS/src` | 6 个 | 6 个 | 无 |
| `FreeRTOS/port` | 2 个 | 2 个 | 无 |
| `STemWin/Config` | — | **2 个** | **+ `GUIConf.c`（GUI 堆配置）/ `LCDConf_FlexColor_Template.c`（显示驱动配置）** |
| `STemWin/OS` | — | **1 个** | **+ `GUI_X_FreeRTOS.c`（emWin↔FreeRTOS 适配层）** |
| `STemWin/Lib` | — | **1 个 .lib** | **+ `STemWin522_CM3_OS_Keil.lib`（SEGGER 闭源 GUI 库，ST 芯片免费授权）** |
| `IncludePath` | 12 条 | **15 条** | + `User/lcd`、`STemWin522/Config`、`STemWin522/inc`、`STemWin522/OS`（实为 +4 减1，原 `User/tasks` 保留） |
| Define | `STM32F10X_HD, USE_STDPERIPH_DRIVER` | **+ `OS_SUPPORT`** | 打开 GUI_OS 多任务支持 |

**必须区分三类"新增"**：

- **ST 官方标准库**：仅 `stm32f10x_fsmc.c` 一个（挂在 FWLB，`Libraries/FWlib/src/` 下 23 个 `.c` 仍未全挂）；
- **第三方 GUI 库**：STemWin 的 `.lib` + 2 个 Config + 1 个 OS 适配（闭源库 + 配置层，**不是自写模块**）；
- **自写模块**：`User/lcd/bsp_ili9341_lcd.c`、`User/tasks/app_gui.c`（挂在 USER）。

---

## 5. 三个隐藏坑（查证记录，避免下次踩）

1. **相对路径失效**：野火例程里 `#include "..\User\lcd\bsp_ili9341_lcd.h"`，本工程文件移到 `User/lcd/` 和 `STemWin522/Config/` 后该相对路径不成立——统一改成 `#include "bsp_ili9341_lcd.h"`，靠 IncludePath 解析。
2. **`INCLUDE_xTaskGetTickCount` 默认是 0**：不显式打开，`GUI_X_FreeRTOS.c` 里的 `xTaskGetTickCount()` 会被裁掉，链接报 undefined。
3. **`xSemaphoreHandle` 老类型名**：FreeRTOS v9 里已改为 `SemaphoreHandle_t`，但 `FreeRTOS.h` 保留了 `#define xSemaphoreHandle SemaphoreHandle_t` 兼容宏，所以野火例程的 `GUI_X_FreeRTOS.c` 可直接编译，无需改源码。

---

## 6. 验收清单（交付前自检）

- [x] 所有新建路径/文件名全英文 ASCII（`task10-emwin-smartband-ui`、`Task10_EmWinSmartBandUI.hex`）
- [x] 库变化对比表已写（含 FWLB/CMSIS/USER/IncludePath 逐项）
- [x] Keil UV4 编译 `0 Error(s), 0 Warning(s)`（build log 第 68 行）
- [x] `.uvprojx` 勾了 `<CreateHexFile>1</CreateHexFile>`
- [x] `Task10_EmWinSmartBandUI.hex` 已生成（159687 B），BUILD 标记 `PORTRAIT 240x320`，时间戳 10:30:13 晚于编译
- [x] SRAM 实测 54.78KB < 64KB
- [ ] **烧录由老丁手动完成**（不主动烧录，职责止于 hex 正确）

---

## 7. 下一章预告

任务 11：**XPT2046 电阻触摸 + emWin 校准**——把「按键切页」升级为「触摸按钮」，涉及模拟 SPI、触摸校准（XBF 字库/校准参数存外部 FLASH）。届时会引入 `GUI_X_Touch_Analog.c` 和触摸校准流程。
