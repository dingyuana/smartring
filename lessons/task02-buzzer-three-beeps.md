# 任务 2 · 蜂鸣器三声提示音

> 从纯净模板出发，第一次往 `User/` 里加功能模块。目标不是"让蜂鸣器响"，而是**学会按模块组织代码，并亲手复现任务 1 讲的"新模块接入三步"**。

| 项 | 内容 |
|---|---|
| 课时 | 2 课时（90 min） |
| 前置 | 任务 1（工程框架 + 库的使用） |
| 起点工程 | 任务 1 纯净模板 `Demo_Code` 的副本 |
| 交付工程 | `projects/task02-buzzer-three-beeps/`（已实测 **0 Error / 0 Warning**） |
| 验收现象 | 上电后蜂鸣器播放 **3 轮「短—短—长」共 9 声**，每轮间停约 1.5s，三轮后**停止不响** |
| 节奏参数 | 短 100ms / 间隔 150ms / 短 100ms / 间隔 150ms / 长 300ms / 轮末停 1500ms × 3 轮 |
| 复用卡片 | `kp-stm32-gpio-pushpull`、`kp-stm32-stdlib-project`、`kp-stm32-buzzer-led`（见文末） |

---

## 1. 任务目标与决策回顾

老丁定下的三条约束，决定了本任务的实现方式：

| 决策 | 取值 | 对实现的影响 |
|---|---|---|
| 三声节奏 | **短短长**（复用原 STEP4 模式） | 100/100/300ms，声间隔 150ms，轮末停 1.5s |
| 播放次数 | **3 轮共 9 声，播完停止**（老丁 17:02 定） | `for` 循环 3 次，不是 `while(1)` 无限循环 |
| 延时方案 | **空循环延时** | 故意不精确，为后续 SysTick/RTOS 精确延时做对比铺垫 |
| 代码落点 | **新建独立工程** | `projects/task02-buzzer-three-beeps/`，任务 1 模板保持原样 |

**为什么空循环是"故意"的**：空循环的时长随编译优化等级、主频变化——这在工程上是个缺点，但在教学上是个**伏笔**。学生先看到"我写 100ms 结果不一定响 100ms"，后面学 SysTick 和 FreeRTOS 时基时才会真正理解"精确时基"的价值。

---

## 2. 硬件依据（先接线，再看代码）

| 项 | 值 | 依据 |
|---|---|---|
| 控制引脚 | **PA8**（`GPIOA`, `GPIO_Pin_8`） | 板载蜂鸣器电路 |
| 端口时钟 | `RCC_APB2Periph_GPIOA` | GPIOA 挂 APB2 |
| 跳帽 | **J20 ↔ J21 必须接上**（出厂默认已接） | 不接不响 |
| 有效电平 | **高电平响 / 低电平停** | `GPIO_SetBits` → ON；见下方⚠️ |
| GPIO 模式 | 通用推挽输出 `GPIO_Mode_Out_PP`，50MHz | 有源蜂鸣器，给电平即响 |
| 上电初态 | 静音（`GPIO_ResetBits`） | 避免复位瞬间异响 |

> ⚠️ **纠错**：知识库卡片 `kp-stm32-buzzer-led.md` 写「低电平有效」，那是**错误**的——低电平有效的是板载 RGB LED（PB0/PB5）。蜂鸣器是**高电平响**。本任务以代码和官方 Doc 为准，讲课时务必纠正，别让学生抄错。

---

## 3. 从纯净模板到任务工程：逐文件改动清单

### 3.1 起点状态（任务 1 留下的纯净模板）

```
User/
├── main.c                ← 空函数
├── stm32f10x_conf.h      ← 库开关（不动）
├── stm32f10x_it.c/.h     ← 中断模板（未挂进工程）
Project/.../iSO-STM32.uvprojx
  USER 分组：只有 main.c
  IncludePath：已预留 ..\..\User\beep 等目录（但目录不存在）
```

**关键点**：模板预留了 `User\beep` 路径，但 `beep/` 目录本身不存在——这正是任务 1 讲过的"预留骨架"。本任务要把它填起来，并**新加** `delay/` 目录。

### 3.2 新建的两个模块

按"一个功能一个子目录"：

```
User/
├── beep/                       ← 模块 1：蜂鸣器驱动
│   ├── bsp_beep.h                 引脚宏 + ON/OFF + 函数声明
│   └── bsp_beep.c                 PA8 初始化 + On/Off 实现
├── delay/                      ← 模块 2：空循环延时
│   ├── bsp_delay.h                Delay() 声明 + 节奏宏
│   └── bsp_delay.c                Delay() 实现
└── main.c                      ← 应用：编排短短长节奏
```

**为什么蜂鸣器和延时要分两个目录？** 因为它们是两个独立功能：蜂鸣器管"发声音"，延时管"等多久"。分开放，以后延时换成 SysTick 或 RTOS 时，只动 `delay/`，蜂鸣器代码一行不改——这就是模块化的价值。

### 3.3 三个核心文件逐段讲

**① `bsp_beep.c` — 蜂鸣器驱动（标准库四步配置法）**

```c
void BEEP_GPIO_Config(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;

    RCC_APB2PeriphClockCmd(macBEEP_GPIO_CLK, ENABLE);   /* 1. 开时钟 */

    GPIO_InitStructure.GPIO_Pin   = macBEEP_GPIO_PIN;   /* 2. 填结构体 */
    GPIO_InitStructure.GPIO_Mode  = GPIO_Mode_Out_PP;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;

    GPIO_Init(macBEEP_GPIO_PORT, &GPIO_InitStructure);  /* 3. 库函数写寄存器 */

    GPIO_ResetBits(macBEEP_GPIO_PORT, macBEEP_GPIO_PIN);/* 4. 默认静音 */
}
```

**教学话术**：「这四步是标准库配置任何 GPIO 外设的固定套路——开时钟、填结构体、调 Init、设初态。记住这个套路，后面 LED、按键、I2C 全是这个模板的变体。」

```c
void BEEP_On(void)  { GPIO_SetBits(macBEEP_GPIO_PORT, macBEEP_GPIO_PIN); }  /* BSRR 置位 */
void BEEP_Off(void) { GPIO_ResetBits(macBEEP_GPIO_PORT, macBEEP_GPIO_PIN); }/* BRR 清零 */
```

回链任务 1：`GPIO_SetBits()` 剥开就是 `GPIOx->BSRR = GPIO_Pin`——一条寄存器赋值。

**② `bsp_delay.h` — 空循环延时 + 节奏宏**

```c
void Delay(__IO uint32_t nCount);   /* __IO = volatile，防 -O2 把循环优化掉 */

#define DELAY_SHORT     ((uint32_t)0x0C0000)   /* 短声 ~100ms */
#define DELAY_GAP       ((uint32_t)0x120000)   /* 间隔 ~150ms */
#define DELAY_LONG      ((uint32_t)0x240000)   /* 长声 ~300ms */
#define DELAY_ROUND_END ((uint32_t)0xB40000)   /* 轮末停 ~1500ms */
```

**两个必须讲清的点**：
- **`__IO` 不能省**：不加 volatile，`-O2` 编译器会认为空循环"没副作用"直接删掉，延时就没了。
- **时长是经验值，不是精确值**：`0x0C0000 ≈ 100ms` 是在 72MHz / `-O2` 下标定的。换优化等级、换主频都得重新测。让学生用手机秒表粗测验证，亲眼看到误差。

**③ `main.c` — 应用编排**

```c
static void Beep_once(__IO uint32_t dur)
{
    BEEP_On();
    Delay(dur);
    BEEP_Off();
}

static void Beep_three(void)
{
    Beep_once(DELAY_SHORT);      /* 短 */
    Delay(DELAY_GAP);
    Beep_once(DELAY_SHORT);      /* 短 */
    Delay(DELAY_GAP);
    Beep_once(DELAY_LONG);       /* 长 */
    Delay(DELAY_ROUND_END);      /* 轮末停 1.5s */
}

/* 播放轮数：3 轮 × 每轮 3 声 = 共 9 声，播完停止 */
#define BEEP_ROUNDS  3

int main(void)
{
    uint8_t i;

    BEEP_GPIO_Config();          /* PA8 推挽输出，上电静音 */

    for (i = 0; i < BEEP_ROUNDS; i++)
    {
        Beep_three();            /* 每轮：短 — 短 — 长 */
    }

    while (1);                   /* 三轮播完停在这里，蜂鸣器保持静音 */
}
```

**分层思想**：`Beep_once()` 封装"响一声"，`Beep_three()` 封装"一轮节奏"，`main()` 只管"播几轮"和"播完停机"。**应用层不碰寄存器、不碰库函数，只调 BSP 接口**——这就是任务 1 讲的"User 是自己的地盘"的正确用法。

**为什么用 `for` 不用 `while(1)`（老丁 17:02 改的需求）**：最初是无限循环响，改成 3 轮后停止。`BEEP_ROUNDS` 做成宏，改一个数字就能调轮数；末尾 `while(1);` 让程序停在已知位置不跑飞。反汇编实测 `CMP r4,#3 / BLT` 确认只循环 3 次，之后跳到 `B 0x8000500` 自锁。

### 3.4 ★ 库变化对比（每个新项目必做）

**对比基准**：任务 1 的纯净模板 `Demo_Code`。以后每建一个新项目，都要先做这张表，再写代码。

| 对比项 | 模板 | 本任务 | 变化 |
|---|---|---|---|
| `FWLB` 分组 | `misc.c` / `stm32f10x_gpio.c` / `stm32f10x_rcc.c` | 完全相同 | **零新增** |
| `CMSIS` 分组 | `core_cm3.c/.h`、`stm32f10x.h`、`system_stm32f10x.c/.h` | 完全相同 | 零新增 |
| `Libraries/FWlib/src/` | 23 个 `.c` | 23 个 `.c` | 零新增 |
| `USER` 分组 | `main.c` | `main.c` + `bsp_beep.c` + `bsp_delay.c` | 新增 2 个**自写模块** |
| `IncludePath` | 预留 `User\beep` 等 6 条 | 多一条 `User\delay` | 新增 1 条路径 |

**结论：本任务标准库零新增。** 原因是蜂鸣器只用了 `RCC_APB2PeriphClockCmd()`（来自 `stm32f10x_rcc.c`）和 `GPIO_Init()` / `GPIO_SetBits()` / `GPIO_ResetBits()`（来自 `stm32f10x_gpio.c`），这两个库文件模板里**已经挂好了**；空循环延时纯粹是 C 语言的 `for` 循环，一个库函数都不用。

**必须讲清的区别（学生最容易混为一谈）**：

- **库文件**：`Libraries/FWlib/src/` 下 ST 官方提供的 `.c`，挂进 `FWLB` 分组。本任务**没有新增**。
- **自写模块**：`User/xxx/bsp_xxx.c`，我们自己写的，挂进 `USER` 分组。本任务**新增 2 个**。
- "工程里多了 `.c` 文件" ≠ "库增加了"——这是两回事，问学生时要能分清。

**预告**：后面加 USART 才会真往 `FWLB` 挂 `stm32f10x_usart.c`，加 I2C（MPU6050）挂 `stm32f10x_i2c.c`，加定时器挂 `stm32f10x_tim.c`。**那时每个新挂的库都要说明它干什么、为什么现在才需要**——本任务先建立"对比"的习惯。

---

## 4. 新模块接入三步（★ 本任务的工程重点）

任务 1 讲过理论，本任务第一次实操。每加一个模块，必须做三件事：

| 步骤 | 本任务实际改动 | 漏了会怎样 |
|---|---|---|
| ① 建目录写 `.c/.h` | 建 `User/beep/`、`User/delay/` 各两个文件 | 没代码当然不行 |
| ② `.uvprojx` 挂 `.c` 到 USER 分组 | 加 `bsp_beep.c`、`bsp_delay.c` 两项 | 链接错误：`undefined symbol BEEP_On` |
| ③ IncludePath 加模块路径 | 已有 `User\beep`；**新加 `User\delay`** | 编译错误：`cannot open bsp_delay.h` |

**课堂实测**：第 ③ 步我就是故意先漏掉、编译一次，拿到 `cannot open source input file "bsp_delay.h"` 的报错，再补上——**让学生亲眼看一遍这个报错长什么样**，以后自己遇到就知道去查 IncludePath，而不是盯着代码找半天。

最终 `.uvprojx` 的 USER 分组：

```
main.c
bsp_beep.c      ← 本任务新增
bsp_delay.c     ← 本任务新增
```

IncludePath 末尾新增：`..\..\User\delay`

---

## 5. 编译验证结果（已实测）

```
Build target 'Task02_Buzzer'
compiling core_cm3.c...
compiling system_stm32f10x.c...
compiling misc.c...
compiling stm32f10x_gpio.c...
compiling stm32f10x_rcc.c...
compiling main.c...
compiling bsp_beep.c...
compiling bsp_delay.c...
linking...
"..\..\Output\Task02_Buzzer.axf" - 0 Error(s), 0 Warning(s).
```

> 排错记录 1：第一版在节奏宏里写了 `(__IO uint32_t)0x0C0000`，Keil 报 6 条 `warning #191-D: type qualifier is meaningless on cast type`（volatile 加在常量转换上无意义）。已改为 `(uint32_t)`。`__IO` 只保留在 `Delay()` 的形参上——那里才有意义。

> 排错记录 2（★ 真实故障，蜂鸣器不响）：模板工程的 `Options → Output → Create HEX File` **默认是关的**（`.uvprojx` 里 `<CreateHexFile>0</CreateHexFile>`）。代码编译成功只生成 `.axf`，`Output/` 里那个 `Template.hex` 是复制模板时留下的**旧文件**（空 main）。下载它当然不响。修复：勾上 Create HEX File，把 `OutputName` 改成 `Task02_Buzzer`，删除旧 `Template.hex`，重新编译得到 `Output/Task02_Buzzer.hex`。**以后每次下载前必须核对 hex 时间戳晚于最后一次编译**。

---

## 6. 验收与课堂节奏

| 时间 | 动作 | 学生产出 |
|---|---|---|
| 10 min | 看模板现状，确认 `User/` 是空的 | 理解"从纯净起点开始" |
| 20 min | 写 `bsp_beep.c/.h`，讲 GPIO 四步配置法 | 蜂鸣器驱动能单独响 |
| 15 min | 写 `bsp_delay.h` 节奏宏，讲 volatile 和经验值 | 理解延时的不精确性 |
| 20 min | 实操"新模块接入三步"，故意漏第③步看报错 | 亲手复现并修复找不到头文件 |
| 15 min | 编译 0 Error，下载到板子验现象 | 听到 3 轮「短短长」共 9 声后停止 |
| 10 min | 改 `DELAY_LONG` 数值，重新编译对比时长 | 亲眼看到空循环的不精确 |

**验收标准**：
1. 工程编译 0 Error（已验证）。
2. `Output/Task02_Buzzer.hex` 的时间戳晚于最后一次编译；下载的是**这个** hex，不是任何遗留的 `Template.hex`。
3. 上电后蜂鸣器播放 3 轮「短—短—长」共 9 声，轮间停约 1.5s，**三轮后不再响**；不响先查 J20↔J21 跳帽，再查 hex。
4. 随机提问：新加一个 `key` 模块要改工程哪三处？（建目录写文件 / USER 分组挂 `.c` / IncludePath 加路径）

---

## 7. 踩坑与延伸

| 坑 | 现象 | 处理 |
|---|---|---|
| **没勾 Create HEX File** | 编译 0 Error 但蜂鸣器不响，下载的是旧 `Template.hex` | Options → Output → 勾 **Create HEX File**；核对 hex 时间戳；重新编译下载 |
| 忘加 IncludePath | `cannot open bsp_delay.h` | 检查 Options → C/C++ → Include Paths |
| 忘挂 `.c` 到工程 | 链接报 `undefined symbol` | 检查 USER 分组 |
| 跳帽没接 | 蜂鸣器完全不响 | 检查 J20↔J21 |
| `Delay()` 形参没加 `__IO` | `-O2` 下延时失效，三声连成一片 | 形参必须 volatile |
| 时长不准 | 100ms 实际偏长/偏短 | 正常，空循环固有问题；调宏常量，或等后续 SysTick 任务 |
| 卡片误导 | 以为低电平响 | 以本任务代码为准：高电平响 |

**延伸思考（留给后续任务）**：
- 空循环不精确 → 下一个任务用 SysTick 精确延时替换 `delay/`，蜂鸣器代码一行不改（模块化的回报）。
- 进 FreeRTOS 后 → `vTaskDelay()` 接管时基，再换一次 `delay/`——同一套应用层代码，第三次复用。

---

## 8. 复用映射表（知识点不重写）

| 本任务知识点 | 单一真相源 | 本文处理方式 |
|---|---|---|
| GPIO 推挽输出 / 8 种模式 | `kp-stm32-gpio-pushpull.md` | 只说"选 Out_PP、50MHz"，不展开 |
| 标准库工程结构 / 新模块接入 | `kp-stm32-stdlib-project.md` | 引用三层结论，实操步骤详写 |
| 蜂鸣器高电平有效 | `kp-stm32-buzzer-led.md` | ⚠️ 卡片有误，以本任务代码为准 |
| 旧工程缺陷（BEEP_STEP） | `kp-stm32-legacy-defects.md` | 本任务已弃用 STEP 宏，从头建模块 |
| 编译标准 C90 / volatile | `.uvprojx` 的 `<uC99>0</uC99>` | 讲 volatile 必要性，不展开 C90 语法 |

---

## 9. 板书收尾

> 从今天起，`User/` 里一个功能一个文件夹。
> **先对比库 → 写模块 → 挂工程 → 加路径**，四步缺一不可。
> 蜂鸣器会响了不重要，重要的是你知道为什么它通过 `bsp_beep.h` 这层接口响——下次换成 LED、换成传感器，套路一模一样。
