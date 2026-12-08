# 任务 3 · RGB 三色 LED 混色循环

> 从任务 2 出发，第一次**复用已建的模块**（`delay/`），并新增一个 GPIO 输出模块（`led/`）。目标不是"灯亮了"，而是**学会低电平有效外设的驱动写法，并体会模块化的回报**——延时逻辑一行不改，换个调用方就能从蜂鸣器变成 LED。

| 项 | 内容 |
|---|---|
| 课时 | 2 课时（90 min） |
| 前置 | 任务 1（框架+库）、任务 2（新模块接入三步） |
| 起点工程 | 任务 2 工程 `projects/task02-buzzer-three-beeps/` 的副本 |
| 交付工程 | `projects/task03-rgb-led/`（已实测 **0 Error / 0 Warning**） |
| 验收现象 | 上电后 RGB 灯按 **红→绿→蓝→黄→紫→青→白→灭** 8 色循环，每色约 500ms，一直循环 |
| 约束 | **不使用定时器**，沿用任务 2 的 `delay/` 空循环；`(sizeof(color_cycle)/sizeof(...))=8` |
| 复用卡片 | `kp-stm32-buzzer-led`、`kp-stm32-gpio-pushpull`、`kp-stm32-stdlib-project`（见文末） |

---

## 1. 任务目标与决策回顾

| 决策 | 取值 | 对实现的影响 |
|---|---|---|
| 点亮模式 | **三色混色循环**（老丁确认） | 8 状态：红/绿/蓝/黄/紫/青/白/灭，不是轮流单亮 |
| 每色时长 | **约 500ms**（老丁确认） | `DELAY_COLOR = 0x3C0000` = 5 × 任务2短声 |
| 循环方式 | **无限循环** | `while(1)` 包裹 8 色循环表，与任务 2"三轮后停"不同 |
| 延时方案 | **空循环，不用定时器** | 课程还没讲定时器，复用任务 2 的 `delay/` 模块 |
| 代码落点 | **新建独立工程** | `projects/task03-rgb-led/`，任务 1/2 保持原样 |

**为什么不用定时器**：课程进度到 GPIO 输出，还没讲 TIM。用空循环延时是刻意的——学生先建立"我能控制节奏"的直觉，等后面学 SysTick/TIM 时再回头替换 `delay/`，让孩子亲手体会"精确时基"的价值。

---

## 2. 硬件依据（★ 与蜂鸣器相反的有效电平）

| 项 | 值 | 依据 |
|---|---|---|
| 红灯 | **PB0** | 指南者板载 RGB 全彩 LED |
| 绿灯 | **PB1** | 同上 |
| 蓝灯 | **PB5** | 同上 |
| 端口时钟 | `RCC_APB2Periph_GPIOB` | 三路都在 GPIOB，一次开 |
| 有效电平 | **低电平点亮**（输出低=亮，输出高=灭） | GPIO 灌电流能力强于拉电流，LED 共阳接法 |
| GPIO 模式 | 通用推挽输出 `GPIO_Mode_Out_PP`，50MHz | — |
| 上电初态 | 全灭（三路输出高） | `LED_ALL_OFF()` |

> ⚠️ **本课最重要的认知冲突**：任务 2 蜂鸣器 PA8 是**高电平响**，本任务 LED 是**低电平亮**。同样调用 `GPIO_SetBits/ResetBits`，一个置位亮、一个复位亮——**宏定义必须按外设的有效电平做逻辑反转**，不能照抄。知识库卡片 `kp-stm32-buzzer-led.md` 讲的就是这个对比，以本任务代码为准。

**混色原理**：RGB 三原色，按位组合出 8 种状态（`1`=该色亮，`0`=灭）：

| 颜色 | R | G | B | 说明 |
|---|---|---|---|---|
| 红 | 1 | 0 | 0 | 三原色 |
| 绿 | 0 | 1 | 0 | 三原色 |
| 蓝 | 0 | 0 | 1 | 三原色 |
| 黄 | 1 | 1 | 0 | 红 + 绿 |
| 紫 | 1 | 0 | 1 | 红 + 蓝 |
| 青 | 0 | 1 | 1 | 绿 + 蓝 |
| 白 | 1 | 1 | 1 | 红 + 绿 + 蓝 |
| 灭 | 0 | 0 | 0 | 全灭 |

---

## 3. 从任务 2 到任务 3：逐文件改动清单

### 3.1 起点状态（任务 2 工程副本）

```
User/
├── beep/       ← 本任务删除（蜂鸣器用不到了）
├── delay/      ← 原封不动复用 ★
├── main.c      ← 重写
```

**第一步动作**：删掉 `User/beep/`，工程 USER 分组里摘掉 `bsp_beep.c`，挂上 `bsp_led.c`。延时的 `.c/.h` 一个字不改（只在 `.h` 加一个宏，见 3.3）。

### 3.2 新建 LED 模块：`bsp_led.h` / `bsp_led.c`

按"一个功能一个子目录"，建 `User/led/`。头文件分三层：

**① 硬件宏（换板只改这里）**

```c
#define macLED_R_GPIO_PORT   GPIOB
#define macLED_R_GPIO_CLK    RCC_APB2Periph_GPIOB
#define macLED_R_GPIO_PIN    GPIO_Pin_0      /* 红 */
/* G=PB1, B=PB5 同理 */
```

**② 单色控制（低电平有效，逻辑反转）**

```c
#define LED_R(GN)   if (GN) GPIO_ResetBits(macLED_R_GPIO_PORT, macLED_R_GPIO_PIN); \
                    else    GPIO_SetBits(macLED_R_GPIO_PORT, macLED_R_GPIO_PIN)
```

**教学话术**：「参数 `GN=1` 表示"要亮"，但低电平有效，所以调的是 `GPIO_ResetBits`（输出低）。**逻辑和蜂鸣器正好反过来**——这就是外设驱动不能照抄的原因。」

**③ 混色宏（一次设置三路，避免中间态闪烁）**

```c
#define LED_COLOR(R_ON, G_ON, B_ON)   do { \
        LED_R(R_ON); LED_G(G_ON); LED_B(B_ON); \
    } while (0)
```

**为什么用 `do{}while(0)`**：宏在多语句场景下必须用 `do{}while(0)` 包起来，否则在 `if...else` 里展开会破坏控制流。这是 C 语言写多语句宏的标准技巧。

**驱动实现（`bsp_led.c`）**：标准库四步配置法——开时钟、填结构体、调 `GPIO_Init`、设初态。三个引脚一次初始化（用 `|` 合并 Pin），末尾 `LED_ALL_OFF()` 让上电全灭。末尾再提供 8 个真正的颜色函数（如 `void LED_RED(void){ LED_COLOR(1,0,0); }`），供 `main.c` 的函数指针数组调用。

### 3.3 复用 `delay/` 模块（★ 模块化的回报）

`bsp_delay.c`（`Delay()` 实现）**原封不动**。`bsp_delay.h` 只加一行宏：

```c
#define DELAY_COLOR   ((uint32_t)0x3C0000)   /* 每种颜色 ~500ms（= 5×短声 0xC0000） */
```

**教学话术**：「任务 2 我们建 `delay/` 时，是为了蜂鸣器；现在换成 LED，这个模块一行没改就能用——这就是模块化的意义。**换应用不改驱动**。」

### 3.4 `main.c` — 用函数指针数组做循环表

```c
typedef void (*ColorFunc)(void);

static const ColorFunc color_cycle[] =
{
    LED_RED, LED_GREEN, LED_BLUE, LED_YELLOW,
    LED_PURPLE, LED_CYAN, LED_WHITE, LED_ALL_OFF
};
#define COLOR_COUNT  ((uint8_t)(sizeof(color_cycle) / sizeof(color_cycle[0])))

int main(void)
{
    uint8_t i;
    LED_GPIO_Config();
    while (1)
    {
        for (i = 0; i < COLOR_COUNT; i++)
        {
            color_cycle[i]();     /* 函数指针调用当前颜色 */
            Delay(DELAY_COLOR);   /* 空循环 500ms，不用定时器 */
        }
    }
}
```

**为什么用函数指针数组**：把"有哪些颜色、什么顺序"（数据表）和"怎么循环播放"（流程）分开。想加一种颜色或改顺序，只动 `color_cycle[]` 这张表，主循环一行不改。这是 C 语言实现"状态表驱动"的常用套路，比写 8 段 `if-else` 清爽得多。

**为什么颜色要写成函数而不是宏**：宏（如 `LED_COLOR(1,0,0)`）在预处理期展开，不能取地址放进数组；写成 `void LED_RED(void)` 这样的真函数才有函数指针。

### 3.5 ★ 库变化对比（每个新项目必做）

**对比基准**：任务 2 工程 `projects/task02-buzzer-three-beeps/`。

| 对比项 | 任务 2 | 任务 3 | 变化 |
|---|---|---|---|
| `FWLB` 分组 | `misc.c` / `stm32f10x_gpio.c` / `stm32f10x_rcc.c` | 完全相同 | **零新增** |
| `CMSIS` 分组 | `core_cm3.c/.h`、`stm32f10x.h`、`system_stm32f10x.c/.h` | 完全相同 | 零新增 |
| `Libraries/FWlib/src/` | 23 个 `.c` | 23 个 `.c` | 零新增 |
| `USER` 分组 | `main.c` + `bsp_beep.c` + `bsp_delay.c` | `main.c` + **`bsp_led.c`** + `bsp_delay.c` | `bsp_beep.c` 换 `bsp_led.c` |
| `IncludePath` | `...\User\led`（原大写 Led 预留）等 | 改小写 `User\led` | 大小写规范化，路径数不变 |

**结论：本任务标准库零新增。** 原因：LED 和蜂鸣器一样只用 GPIO 输出——`GPIO_Init()` / `GPIO_SetBits()` / `GPIO_ResetBits()`（来自 `stm32f10x_gpio.c`）和 `RCC_APB2PeriphClockCmd()`（来自 `stm32f10x_rcc.c`），这两个库文件模板里已挂好；空循环延时不用库。

**USER 分组的变化要说清**：`bsp_beep.c` 被 `bsp_led.c` **替换**（不是新增）——蜂鸣器在这个任务里用不到，删掉了；`bsp_delay.c` 保留复用。这也是"一个功能一个子目录"的便利：不需要的模块整目录删掉即可，不留残留。

**后续何时才真正新增库**：加 USART 挂 `stm32f10x_usart.c`、加 I2C（MPU6050）挂 `stm32f10x_i2c.c`、加定时器挂 `stm32f10x_tim.c`——那时才要逐个点名库文件和作用。

---

## 4. 新模块接入三步（本任务的取舍）

| 步骤 | 本任务实际改动 | 说明 |
|---|---|---|
| ① 建目录写 `.c/.h` | 建 `User/led/`，写 `bsp_led.c/.h` | 新模块 |
| ② `.uvprojx` 挂 `.c` 到 USER 分组 | 摘 `bsp_beep.c`，挂 `bsp_led.c` | 一换一 |
| ③ IncludePath 加模块路径 | `User\Led` 已预留，只需统一成小写 `User\led` | 用了模板预留骨架 |

**与任务 2 的不同**：任务 2 的 `delay/` 是全新目录要加路径；本任务的 `led/` 是任务 1 就预留好的骨架（`User\Led`），只需大小写规范化——**印证了任务 1"预留目录别删"的教学点**。

---

## 5. 编译验证结果（已实测）

```
Build target 'Task03_RGB_LED'
"..\..\Output\Task03_RGB_LED.axf" - 0 Error(s), 0 Warning(s).
```

**hex**：`projects/task03-rgb-led/Output/Task03_RGB_LED.hex`（4318 字节，17:24，Create HEX File 已勾）。

**反汇编实测**（fromelf）：

| 检查项 | 证据 | 结论 |
|---|---|---|
| 颜色函数齐全 | 符号表有 `LED_RED/GREEN/BLUE/YELLOW/PURPLE/CYAN/WHITE/ALL_OFF` 8 个入口 | ✓ |
| 函数指针调用 | main 里 `LDR r0,[r1,r4,LSL #2]` → `BLX r0` | ✓ 从数组取函数地址调用 |
| 循环 8 次 | `CMP r4,#8 / BLT`，之后 `B` 回到开头无限循环 | ✓ |
| 500ms 延时 | `MOV r0,#0x3c0000` → `BL Delay` | ✓ |
| 初始化先行 | `BL LED_GPIO_Config` 在主循环前 | ✓ |

> 排错记录：初版把 8 种颜色写成无参宏（如 `#define LED_RED() LED_COLOR(1,0,0)`），放进函数指针数组时编译不通过——宏在预处理期展开、不是函数、取不到地址。改为在 `bsp_led.c` 里定义 8 个真正的 `void LED_xxx(void)` 函数后才通过。**教训：宏不能当函数指针用。**

---

## 6. 验收与课堂节奏

| 时间 | 动作 | 学生产出 |
|---|---|---|
| 10 min | 对比蜂鸣器 PA8 与 LED PB0/1/5 的有效电平 | 理解高低电平逻辑反转 |
| 20 min | 写 `bsp_led.h` 硬件宏 + 低电平有效宏 + 混色宏 | RGB 驱动能单独点某色 |
| 15 min | 讲混色原理，填 8 色函数 | 能说出黄/紫/青由哪两色组成 |
| 20 min | 复用 `delay/`，只加一个 `DELAY_COLOR` 宏 | 体会模块化：驱动不变换应用 |
| 15 min | 写函数指针数组循环表，编译下载验现象 | 看到 8 色循环 |
| 10 min | 改 `color_cycle[]` 顺序，重新编译对比 | 理解表驱动的好处 |

**验收标准**：
1. 工程编译 0 Error（已验证）。
2. hex 时间戳晚于最后一次编译；下载的是 `Task03_RGB_LED.hex`。
3. 上电后 RGB 灯按红→绿→蓝→黄→紫→青→白→灭循环，每色约 500ms，一直循环。
4. 不亮先查：hex 是否最新、LED 低电平有效逻辑是否反转、PB0/PB1/PB5 是否接对。
5. 随机提问：① 为什么 LED 的 ON 写成 `GPIO_ResetBits`？（低电平有效）② 为什么颜色写成函数不写成宏？（函数指针要取地址）③ 本任务库有没有新增？（零新增，复用 gpio/rcc）

---

## 7. 踩坑与延伸

| 坑 | 现象 | 处理 |
|---|---|---|
| 有效电平照抄蜂鸣器 | LED 常亮或全灭、颜色反了 | LED 低电平有效：亮=`ResetBits`，灭=`SetBits` |
| 宏当函数指针用 | 编译报类型不匹配 | 颜色写成真函数 `void LED_xxx(void)` |
| 多语句宏没包 `do{}while(0)` | 在 `if-else` 里展开出错 | 多语句宏一律 `do{}while(0)` |
| 忘记设上电初态 | 复位瞬间 LED 乱闪 | 初始化末尾 `LED_ALL_OFF()` |
| 没勾 Create HEX File | 编译 0 Error 但下载旧 hex | 任务 2 的坑，已继承修复；核对 hex 时间戳 |
| 空循环时长不准 | 500ms 实际偏长/偏短 | 正常，空循环固有问题；等后续 SysTick/TIM |

**延伸思考（留给后续任务）**：
- 换 SysTick / TIM 精确延时 → `delay/` 再换一次，LED 和蜂鸣器代码都不动。
- 学定时器后 → 用 PWM 做呼吸灯/调亮度，`led/` 模块升级，应用层依旧只调接口。

---

## 8. 复用映射表（知识点不重写）

| 本任务知识点 | 单一真相源 | 本文处理方式 |
|---|---|---|
| 蜂鸣器高电平 vs LED 低电平 | `kp-stm32-buzzer-led.md` | 引用对比结论，以本任务代码为准 |
| GPIO 推挽输出 / 8 种模式 | `kp-stm32-gpio-pushpull.md` | 只说"选 Out_PP、50MHz"，不展开 |
| 标准库工程结构 / 新模块接入 | `kp-stm32-stdlib-project.md` | 引用"新模块三步"，实操差异详写 |
| 空循环延时不精确 | 任务 2 教案 §3.3 + `bsp_delay.h` 注释 | 复用结论，不重复论证 |
| 编译标准 C90 | `.uvprojx` 的 `<uC99>0</uC99>` | 提醒函数指针数组初始化写法兼容 C90 |

---

## 9. 板书收尾

> 同样是 GPIO 输出，蜂鸣器高电平响、LED 低电平亮——**外设的有效电平决定宏怎么写，驱动不能照抄**。
> 任务 2 建的 `delay/`，任务 3 原封不动拿来用——**这就是模块化的回报**。
> 库零新增，因为用的还是 gpio/rcc；变的是 User 层的模块，不是 ST 的库。
