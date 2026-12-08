# 任务 1 · 项目框架与库的使用

> **本任务代码零改动**。讲解基准是 `Demo_Code` 的**初始模板形态**：一个只包含「工程框架 + 标准库函数」、不含任何业务代码的空白工程。
> 教学目标只有一个：让学生能看着这个工程说清楚「库是什么、工程怎么把库编进来、我们自己该写什么、不该碰什么」。**库的使用是本课重点**。

| 项 | 内容 |
|---|---|
| 课时 | 2 课时（90 min） |
| 前置知识 | C 语言结构体/宏/头文件；数字电路高低电平；不要求会画时钟树 |
| 讲解基准 | `Demo_Code`：Keil MDK5 + 标准外设库 V3.5.0，初始状态 = 框架 + 库，**无业务程序** |
| 验收 | 学生能口述库的四层调用链；能说出一个新外设要改工程哪几处 |
| 复用 | 理论不重写，回链知识库卡片（见文末映射表） |

> **关于模板现状的说明**（讲给学生听）：
> 初始模板不应该包含蜂鸣器等具体应用程序——那些是后续任务才逐步添加的业务代码。
> 当前 `Demo_Code` **已经是纯净模板**：`main.c` 只有空函数，`User/` 下只有 `main.c`、`stm32f10x_conf.h`、`stm32f10x_it.c/.h`，没有任何业务模块。蜂鸣器是任务 2 才加进去的，本任务完全不涉及。
> 提示：`Output/` 和 `.bak` 里可能还有旧版 BEEP 的历史编译产物/备份（`bsp_beep.o` 等），那是遗留文件、不是源码，讲框架时忽略即可（可用 `keilkill.bat` 清理）。
> 本任务只认「框架 + 库」这部分——它是一个嵌入式工程真正稳定、可复用的地基。

---

## 1. 先看全景：初始模板应该是什么

带学生打开工程，第一件事不是读某个 `.c`，是看目录。一个标准库空白模板的骨架长这样：

```
Demo_Code/
├── User/                       ← 应用代码区（初始应为空或只有模板文件）
│   ├── main.c                     主程序入口（初始为空循环）
│   ├── stm32f10x_conf.h           库开关：决定哪些外设头被包含
│   ├── stm32f10x_it.c/.h          中断服务函数模板
│   └── <模块名>/                   ← 后续任务按功能建子目录（如 beep/、key/、dht11/）
├── Libraries/                  ← ST 标准库，**只读，永远不要改**
│   ├── CMSIS/                     内核层 + 启动文件
│   │   ├── core_cm3.c/.h          Cortex-M3 内核访问层（ARM 提供）
│   │   ├── stm32f10x.h            器件头文件：寄存器地址/位定义总入口
│   │   ├── system_stm32f10x.c/.h   SystemInit() / SystemCoreClock
│   │   └── startup/               8 个启动文件，本工程选 hd（高密度）
│   └── FWlib/                     标准外设库 V3.5.0（ST 提供）
│       ├── inc/   23 个 .h        外设函数原型、结构体、宏
│       └── src/   23 个 .c        外设函数实现
├── Project/RVMDK(uv4)/
│   └── iSO-STM32.uvprojx       ← 工程配置：分组 / 头文件路径 / 编译宏 / 芯片型号
├── Doc/                          实验文档
├── Output/  Listing/             编译产物（.gitignore 已排除）
├── 野火_指南者原理图_2020-05-06.pdf
└── keilkill.bat                   一键清理编译产物
```

**一句话归纳**：`Libraries/` 是 ST 写给我们的工具箱，`.uvprojx` 是告诉我们「怎么用这个工具箱」的说明书，`User/` 才是我们自己写代码的地方。初学者 90% 的报错，不是代码错，是没分清这三件事。

> 提醒：`User/` 下的具体业务模块（蜂鸣器、按键、传感器…）是**后续任务**逐个加进来的。初始模板里 `User/` 应该是干净的——这正是本任务「空白模板」的含义。

---

## 2. 四层架构：一次库函数调用穿透四层

标准库工程分四层，这是本课的主线图：

| 层 | 代表文件 | 谁写的 | 作用 |
|---|---|---|---|
| ① USER 应用层 | `main.c` + `User/<模块>/` | 学生 | 业务逻辑：调库函数完成功能 |
| ② FWlib 标准外设库 | `stm32f10x_gpio.c`、`rcc.c`、`misc.c` | ST | 把「配置引脚」翻译成「写寄存器」 |
| ③ CMSIS 内核层 | `stm32f10x.h`、`system_stm32f10x.c`、`core_cm3.h` | ST/ARM | 寄存器地址映射、系统时钟、内核指令 |
| ④ STARTUP 启动 | `startup_stm32f10x_hd.s` | ST | 上电第一跳：栈指针、向量表、复位后调 `main` |

**课堂演示**（用库 API 本身举例，不涉及任何具体应用）：
打开 `Libraries/FWlib/src/stm32f10x_gpio.c`，找到 `GPIO_Init()`，看它最后写入 `GPIOx->CRL`/`CRH` 寄存器；再看 `GPIO_SetBits()`（第 358 行），剥开只有一条语句：

```c
void GPIO_SetBits(GPIO_TypeDef* GPIOx, uint16_t GPIO_Pin)
{
  assert_param(IS_GPIO_ALL_PERIPH(GPIOx));
  assert_param(IS_GPIO_PIN(GPIO_Pin));
  GPIOx->BSRR = GPIO_Pin;          /* 最终就是这一行寄存器赋值 */
}
```

**教学话术**：「所谓库函数，剥开就是一条写寄存器的语句。库的价值不是魔法，是帮你把几百个寄存器的位定义记好了、把参数检查做好了。我们调它，它替我们写寄存器——这就是标准库存在的意义。」

---

## 3. 重点：库到底怎么用

本任务核心，五个点，每点都要在 Keil 里现场指给学生看。

### 3.1 标准库由两部分组成：CMSIS + FWlib

- **CMSIS**（Cortex Microcontroller Software Interface Standard）：ARM 定的内核接口标准。`core_cm3.h` 封装内核寄存器和 SysTick；`stm32f10x.h` 是 ST 按 CMSIS 规范写的器件头文件，定义**所有寄存器的地址和位域**；`system_stm32f10x.c` 里的 `SystemInit()` 把时钟配到 72MHz，并把频率记在全局变量 `SystemCoreClock` 里。
- **FWlib**（Standard Peripheral Library）：ST 写的外设驱动。每个外设一对 `.c/.h`，把寄存器操作封装成 `GPIO_Init()`、`USART_SendData()` 这样的函数。本工程是 **V3.5.0**（头文件头部可查到版本和 2011 年日期）。

**关键认知**：`stm32f10x.h` 是「总入口」——只要 `#include "stm32f10x.h"`，寄存器定义、外设类型、函数原型就全都能用了。为什么它能包含这么多东西？看 3.2。

### 3.2 磁盘上有 23 个外设库，工程只编真正需要的几个——最容易误解的地方

- `Libraries/FWlib/src/` 里躺着 **23 个 `.c`**（GPIO/RCC/TIM/USART/I2C/SPI/ADC… 齐全）。
- 但 `.uvprojx` 的 `FWLB` 分组里，只挂了你工程实际用到的那几个 `.c`（基础框架通常只需 `misc.c`、`stm32f10x_gpio.c`、`stm32f10x_rcc.c`）。

**结论（必须记住）**：`.c` 文件在磁盘上 ≠ 参与编译。Keil 只编译**挂进工程分组**的源文件。
- 后续任务要用 USART，学生要**自己把 `stm32f10x_usart.c` 挂进 FWLB 分组**——这是每个新外设章节的第一个动作。
- 这也是「标准库 vs HAL 库」工程组织的差异伏笔：标准库要手动挑 `.c`，HAL 用 `stm32f1xx_hal_conf.h` 按模块宏开关。

### 3.3 两个宏决定库能不能用

在 `.uvprojx` 的 `<Define>` 里（Options → C/C++ → Define）：

```
STM32F10X_HD, USE_STDPERIPH_DRIVER
```

- `STM32F10X_HD`：告诉 `stm32f10x.h`「这是高密度器件（512KB Flash）」，从而选对寄存器定义和外设数量。本工程 Device 写的是 `STM32F103ZE`（144pin，512KB），与 HD 匹配。
- `USE_STDPERIPH_DRIVER`：在 `stm32f10x.h:8296` 有 `#ifdef USE_STDPERIPH_DRIVER → #include "stm32f10x_conf.h"`。**不定义这个宏，整个标准库头文件都不会被包含**，代码里所有库函数调用都会报「未定义」。

**课堂演示**：临时删掉 `USE_STDPERIPH_DRIVER`，编译，让学生看满屏 `undefined symbol`，再改回来。比讲十遍都管用。

### 3.4 conf.h 是库的「总开关面板」

`User/stm32f10x_conf.h` 第 28~50 行列了 23 个 `#include "stm32f10x_xxx.h"`。
- 当前全部未注释——所以任何外设的类型定义（`GPIO_InitTypeDef` 等）和函数原型都能被 `main.c` 看到。
- 真要做代码瘦身，可以注释掉用不到的外设头；但**注意**：只注释 `.h` 不会减少 `.c` 的编译（那是分组决定的），两处要配套。
- 文件末尾 `USE_FULL_ASSERT`：默认关闭，`assert_param(expr)` 是空宏，运行时不做参数检查（省 Flash）。教学阶段**不要打开**，否则要自己实现 `assert_failed()`。

### 3.5 IncludePath 告诉编译器「去哪找头文件」

`.uvprojx` 的 `<IncludePath>`（Options → C/C++ → Include Paths）实测为：

```
..\..\Libraries\CMSIS; ..\..\User; ..\..\Libraries\FWlib\inc;
..\..\User\Led; ..\..\User\SysTick; ..\..\User\usart; ..\..\User\ds18b20;
..\..\User\Key; ..\..\User\beep; ..\..\User\lcd
```

**教学要点**：
- `Libraries\CMSIS` → 找 `stm32f10x.h`；`Libraries\FWlib\inc` → 找 `stm32f10x_gpio.h`；`User` → 找 `stm32f10x_conf.h`。这就是为什么 `#include "stm32f10x.h"` 能成立。
- 后面 6 条（`Led`/`SysTick`/`usart`/`ds18b20`/`Key`/`beep`/`lcd`）指向的目录初始**并不存在**。别删！它们是模板预留的模块位，后续章节会逐个填进去——这正是「不同功能放不同子目录」的现成骨架。
- Keil 忽略不存在的 include 路径，最多一条 warning，不影响编译。

### 3.6 一次调用怎么走完全程：以 `GPIO_Init()` 为例

把前面几点串起来，让学生看着工程走一遍完整链路：

```
main.c 调 GPIO_Init(GPIOA, &init)
   ↓  #include "stm32f10x.h" → 依赖 3.3 的宏、3.4 的 conf.h、3.5 的 IncludePath
stm32f10x_gpio.c 的 GPIO_Init()   ← 依赖 3.2：这个 .c 挂在 FWLB 分组里才会被编译
   ↓  内部用 assert_param() 检查参数（3.4：默认空宏）
写 GPIOA->CRL / CRH 寄存器        ← 寄存器地址来自 CMSIS 的 stm32f10x.h（3.1）
   ↓
硬件引脚配置完成
```

**这条链就是「库的使用」的全部秘密**：头文件让你能写函数调用，工程分组让函数实现被编进程序，宏让头文件被正确包含，CMSIS 让寄存器地址有名字。

---

## 4. 逐文件作用速查（学生问到就能答）

| 文件 | 作用 | 该不该改 |
|---|---|---|
| `User/main.c` | 主程序入口，初始应为空循环 | ✅ 学生写应用代码 |
| `User/stm32f10x_conf.h` | 库总开关：包含哪些外设头 | ⚠️ 一般不动；加外设时才开 |
| `User/stm32f10x_it.c/.h` | 中断服务函数模板 | ⚠️ 当前**未挂进工程**；用到中断才挂 |
| `User/<模块>/bsp_xxx.c` | 板级驱动：开时钟、配引脚、操作函数 | ✅ 后续照此写新模块 |
| `User/<模块>/bsp_xxx.h` | 硬件宏（端口/引脚/时钟）+ 函数声明 | ✅ 换板只改这里的宏 |
| `Libraries/CMSIS/stm32f10x.h` | 寄存器定义 + 自动拉入 conf.h | ❌ 只读 |
| `Libraries/CMSIS/system_stm32f10x.c` | `SystemInit()`：HSE×9 → 72MHz；`SystemCoreClock` | ❌ 只读 |
| `Libraries/CMSIS/core_cm3.h` | Cortex-M3 内核寄存器、SysTick 宏 | ❌ 只读 |
| `Libraries/CMSIS/startup/startup_stm32f10x_hd.s` | 启动汇编：栈、向量表、复位入口 | ❌ 只读；选错型号才换 |
| `Libraries/FWlib/src|inc/` | 23 个外设驱动源码/头文件 | ❌ 只读；按需挂进工程 |
| `.uvprojx` | 工程配置：分组、IncludePath、宏、芯片型号 | ⚠️ 加模块/加外设时改 |
| `keilkill.bat` | 清理 Output/Listing 里的编译产物 | ✅ 可运行 |

---

## 5. 模块子目录约定（为后续所有任务立规矩）

要求「不同功能用不同子目录」。初始模板已经给了骨架，从任务 1 起就按这个约定走：

1. **一个外设/功能 = 一个子目录**，放在 `User/` 下：`User/<模块>/`。IncludePath 里预留的 `Led`/`Key`/`usart`/`SysTick`/`ds18b20`/`lcd` 等就是干这个的。
2. **目录内固定两个文件**：`bsp_xxx.c` + `bsp_xxx.h`（板级支持包，BSP）。
3. **头文件只暴露接口**：`.h` 里放硬件宏（端口/引脚/时钟）+ 函数声明；`.c` 里放初始化和操作函数。
4. **换硬件只改 `.h` 顶部的宏**——把硬件差异收敛到一个文件里，这是 BSP 分层的价值。
5. **新模块接入三步（最容易漏，务必记牢）**：
   ① 建 `User/<模块>/` 并写 `.c/.h`；
   ② `.uvprojx` 的 USER 分组挂 `.c`；
   ③ IncludePath 加 `..\..\User\<模块>\`。
   代码写对了但漏了 ②③，Keil 会报「找不到头文件」或链接错误——这是工程组织问题，不是代码问题。

---

## 6. 三个「看着像错、其实不用动」的遗留项

现场勘察发现三处历史遗留，提前给学生打预防针，避免「好心修坏」：

1. **`<ScatterFile>` 指向不存在的路径**——死字段。实际 `umfTarg=1`（用 Target Dialog 的内存布局），Keil 自动生成 `iSO-STM32.sct`（Flash `0x08000000`/512K，RAM `0x20000000`/64K）。**不要**去 Options → Linker 勾自定义 scatter，否则踩坏路径。
2. **`stm32f10x_it.c/.h` 没挂进工程**——中断向量由启动文件的 `[WEAK]` 默认实现兜底，不挂也能链接。用到中断时再挂。
3. **IncludePath 里若干目录不存在**——Keil 忽略不存在的 include 路径，最多一条 warning，不影响编译。这些是预留模块位，见 §3.5。

另外一条**板型差异**要讲清：工程 Device 写 `STM32F103ZE`（144pin，iSO 板），而配套原理图是**指南者 VET6**（100pin）。引脚定义、寄存器操作通用；但跳帽编号、封装、具体外设引脚**不要跨板硬套**，以各自原理图为准。

---

## 7. 验收与课堂节奏

| 时间 | 动作 | 学生产出 |
|---|---|---|
| 15 min | 看目录树，回答「哪三个部分、哪个能改」 | 能分清 Libraries / .uvprojx / User |
| 25 min | 追 `GPIO_Init()` → `CRL/CRH` 寄存器 | 能说出四层调用链 |
| 20 min | 演示删 `USE_STDPERIPH_DRIVER` 看报错，再恢复 | 理解宏的作用 |
| 15 min | 看 FWLB 分组，对比磁盘 23 个 `.c` | 理解「挂进工程才编译」 |
| 10 min | 讲模块子目录约定 + 三个遗留项 | 知道后续怎么加模块 |
| 5 min | 编译一次，0 Error 验收 | 工程能跑 |

**验收标准**：不要求写代码。随机提问三个问题，答对即通过：
- `GPIO_SetBits()` 最终操作了哪个寄存器？（BSRR）
- 磁盘上 23 个外设 `.c`，为什么只编了几个？（只有挂进 FWLB 分组的才参与编译）
- 下一个模块 `dht11` 该放哪、要改工程哪三处？（`User/dht11/`，挂分组 + 加 IncludePath + 写 `.c/.h`）

---

## 8. 复用映射表（知识点不重写）

| 本任务知识点 | 单一真相源 | 本文处理方式 |
|---|---|---|
| GPIO 推挽输出 / 8 种模式 | `知识库/cards/嵌入式/kp-stm32-gpio-pushpull.md` | 只说「选 Out_PP、50MHz」，不展开 |
| 时钟树 / 72MHz | `知识库/cards/嵌入式/kp-stm32-clock-tree.md`；`system_stm32f10x.c:115` | 只给 `SystemCoreClock=72MHz` 结论 |
| 标准库 `.uvprojx` 现场勘察 | `Demo_Code/Doc/蜂鸣器实验-按步骤实现过程.md` §0 | 引用勘察结论，不重复勘察表 |
| 芯片选型 / Flash 容量 | `Demo_Code/野火_指南者原理图_2020-05-06.pdf` | 人工查阅，不转写 |
| 编译标准 C90 | `.uvprojx` 的 `<uC99>0</uC99>` | 提醒学生写新代码注意（无 `//` 外协议、for 内不声明） |

> ⚠️ 已知卡片冲突：`kp-stm32-buzzer-led.md` 写「低电平有效」，但按代码与官方 Doc 应为**高电平响**（低电平有效的是 RGB LED）。本任务不涉及蜂鸣器，此处仅备案，建议后续单独修卡片。

---

## 9. 板书收尾

> 学嵌入式，先分清三件事：
> **库（Libraries/）是 ST 写给我们的工具，工程配置（.uvprojx）是告诉编译器怎么用这些工具，User/ 才是我们自己写的东西。**
> 初始模板 = 框架 + 库，业务代码是后续任务一个一个加进去的。别把应用代码当成模板的一部分。
