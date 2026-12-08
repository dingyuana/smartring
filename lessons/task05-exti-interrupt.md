# 任务 5 · EXTI 外部中断：按键从「轮询」到「事件驱动」

> 课时：3 课时（135 min）——**本任务中断原理是全书重点，课时最重**
> 工程：`projects/task05-exti-key/`
> hex：`projects/task05-exti-key/Output/Task05_ExtiKey.hex`
> 前置：任务 4（GPIO 输入 + 轮询按键）
> 复用卡片：`kp-stm32-exti-nvic`（EXTI 与 NVIC 中断）

---

## 0. 本章定位：为什么要单独花一章讲中断

前四个任务，程序的执行路线都是**一条直线**：main 从上往下跑，什么时候读按键，由程序员在代码里排好队决定。任务 4 我们已经亲手量出了这条直线的天花板：

- 按键最长等 500ms 才被扫描到
- 按住键时 `Key_Scan()` 死等释放，整个系统停摆

**这两个问题不是代码写得不好，是"轮询"这种机制本身的天花板。**

本章换一种思路：让按键**主动通知** CPU，CPU 平时安心干自己的事，事件来了再打断。这就是中断。它不只是"更快的按键写法"，而是嵌入式系统从**顺序执行**走向**事件驱动**的分水岭——后面 FreeRTOS 的任务调度、传感器数据到达、串口接收，全都建立在这套机制上。

> 板书第一句：**轮询是"我每隔一会儿去看一眼"，中断是"有事你叫我"。**

---

## 1. 任务目标与验收现象

| 项 | 内容 |
|---|---|
| KEY1（PA0） | 按一次：LED 混色显示 **切灭**；再按一次：**恢复** |
| KEY2（PC13） | 按一次：蜂鸣器 **响**；再按一次：**停** |
| 实现方式 | **EXTI 外部中断**，上升沿触发；ISR 只置标志，主循环处理 |
| 定时机制 | **不变**——仍是任务 2 的空循环延时，只把 500ms 拆成 5×100ms 插入检查点 |
| 预期体验 | 按键响应最坏 100ms（任务 4 是 500ms），**按住键系统不再卡死** |

### 与任务 4 的现象对比（课堂必做）

| 实验 | 任务 4（轮询） | 任务 5（中断） |
|---|---|---|
| 快速按一下 KEY2 到蜂鸣器响 | 最长 500ms，时快时慢 | 最长 100ms，明显更跟手 |
| 按住 KEY2 不放 2 秒 | LED 停换色、KEY1 失灵（系统停摆） | LED 继续换色、KEY1 照常响应 |
| 按键期间 CPU 在做什么 | 空转等延时，没去看键 | 正常点灯，事件来了被打断 |

---

## 2. 中断原理（★ 核心知识，逐层讲透）

### 2.1 什么是中断：生活类比

> 你在书桌前写作业（主循环）。
>
> **轮询**：你每写 5 分钟就抬头看一眼门口有没有快递（扫描按键）。代价：抬头那一刻会打断思路，而且快递在你抬头的间隙到达，也得等下一次抬头。
>
> **中断**：你一直写，快递员按门铃（中断请求）。你放下笔去开门（执行 ISR），回来接着写（返回断点）。代价：只有门铃响时才打断，其他时间专心写作业。

映射到代码：

| 生活 | 嵌入式 |
|---|---|
| 写作业 | 主循环 `while(1)` |
| 抬头看门口 | `Key_Scan()` 轮询 |
| 门铃 | 按键电平变化 → EXTI 请求 |
| 去开门 | 执行 ISR |
| 放下笔/回来接着写 | 现场保护（压栈）/ 现场恢复（出栈） |

### 2.2 中断与轮询的本质区别

| | 轮询 | 中断 |
|---|---|---|
| 谁发现事件 | CPU 主动去查 | 硬件主动通知 CPU |
| CPU 占用 | 必须不断查询，空转浪费 | 事件没来时CPU干别的事 |
| 响应延迟 | 取决于轮询周期，**不确定** | 由硬件优先级决定，**确定且短** |
| 多事件 | 串行处理，忙不过来会漏 | 各有中断源，可按优先级嵌套 |
| 代码结构 | 一个大循环里塞满 if | 主循环 + 若干独立 ISR |

**关键认知**：中断不是"让程序变快"，而是**让 CPU 不必把时间花在等待上**。

### 2.3 中断完整链路（六步，必须能背下来）

以 KEY1(PA0) 按下为例，从硬件到代码走完这一条链：

```
① 按键按下，PA0 电平从低变高
        ↓
② EXTI 检测到上升沿 → 挂起寄存器标志置 1（PR 寄存器）
        ↓
③ NVIC 收到中断请求，判断优先级，决定是否响应
        ↓
④ CPU 暂停当前程序，硬件自动压栈（保护现场），
   从中断向量表取出 EXTI0_IRQHandler 的地址并跳转
        ↓
⑤ 执行 ISR：置 s_key1_pressed = 1，清除 EXTI 挂起标志
        ↓
⑥ 执行异常返回，硬件出栈（恢复现场），回到被打断的那条指令继续跑
   → 主循环在下个检查点看到标志，切换 LED
```

**六步里最容易漏的两步**：②的 AFIO 映射（不映射，EXTI 不知道看哪个脚）、⑤的清挂起标志（不清，退出后立刻又进中断）。

### 2.4 中断向量表与响应过程（CM3）

**中断向量表**是内存开头的一张地址表，每项存一个 ISR 的入口地址。发生中断时，CPU 按"中断号"查表，直接跳到对应地址。

- 向量表位于 `0x08000000` 起（Flash 起始），启动文件 `startup_stm32f10x_hd.s` 里定义
- EXTI0 的中断号是 6，EXTI15_10 是 40（可在启动文件里查到 `DCD EXTI0_IRQHandler`）
- 这也是为什么 ISR **函数名必须和启动文件里的名字完全一致**——写错名字，向量表指向默认空函数，中断永远不进

**进入中断时硬件自动做**（不需要写代码）：
1. 压栈：xPSR、PC、LR、R0~R3、R12 共 8 个寄存器
2. 从向量表取 ISR 地址装载到 PC
3. 更新 LR 为特殊值 `EXC_RETURN`，用于异常返回

**退出中断**：ISR 执行 `BX LR`（编译器生成），硬件识别 `EXC_RETURN`，自动出栈恢复现场。

> 教学点：**现场保护是硬件做的，所以中断响应很快**（cm3 只需 12 个时钟周期）。但 ISR 里如果调用复杂函数，会自己再压很多栈，这就慢了——所以 ISR 要短。

### 2.5 NVIC：中断的调度中心

NVIC（Nested Vectored Interrupt Controller，嵌套向量中断控制器）是 CM3 内核的一部分，管三件事：

1. **使能/禁用**每个中断通道（不使能，中断来了也不响应）
2. **优先级**（抢占优先级 + 子优先级）
3. **嵌套**：高优先级中断可以打断低优先级 ISR

#### 抢占优先级 vs 子优先级（考试重点）

| | 作用 | 类比 |
|---|---|---|
| 抢占优先级 | 决定能否**打断**正在执行的中断 | 急诊能打断普通门诊 |
| 子优先级 | 抢占优先级相同时，决定**谁先**被响应 | 同为急诊，按病情排序 |

STM32F103 用 4 位表示优先级，通过**优先级分组**切分这 4 位：

| 分组 | 抢占位数 | 子位数 | 抢占优先级范围 |
|---|---|---|---|
| Group 0 | 0 | 4 | 无抢占能力 |
| **Group 1**（本任务） | 1 | 3 | 0~1 |
| Group 2 | 2 | 2 | 0~3 |
| Group 3 | 3 | 1 | 0~7 |
| Group 4 | 4 | 0 | 0~15 |

本任务 `NVIC_PriorityGroupConfig(NVIC_PriorityGroup_1)`，两个按键都是抢占 1 / 子 1——同级，暂不体现嵌套。任务 6 讲多任务同步时再用不同优先级演示嵌套。

### 2.6 EXTI：外部中断/事件控制器

STM32F103 有 **20 条 EXTI 线**：

- **EXTI0~EXTI15**：对应 GPIO 引脚号（PA0/PB0/PC0…都接到 EXTI0）
- EXTI16~19：PVD、RTC 闹钟、USB 唤醒、以太网唤醒（本阶段不涉及）

两条硬规则：

1. **同一时刻一条 EXTI 线只能接一个端口**。PA0 和 PB0 不能同时用 EXTI0——总线通过 AFIO 的 EXTICR 寄存器选择，后配的会覆盖先配的。
2. **EXTI10~EXTI15 共用同一个中断向量** `EXTI15_10_IRQn`。本任务 KEY2=PC13 属于这一组，所以 ISR 名字是 `EXTI15_10_IRQHandler`，进去后要靠 `EXTI_GetITStatus(EXTI_Line13)` 判断到底是哪条线触发的。

### 2.7 中断触发方式

| 触发方式 | 宏 | 本任务 |
|---|---|---|
| 上升沿 | `EXTI_Trigger_Rising` | **KEY1、KEY2 都用这个** ✓ |
| 下降沿 | `EXTI_Trigger_Falling` | 官方例程 KEY2 用这个（松手触发） |
| 双边沿 | `EXTI_Trigger_Rising_Falling` | 按下松开都触发 |

指南者按键按下为高电平，所以**上升沿 = 按下瞬间触发**，最符合直觉。官方 `18-EXTI` 例程里 KEY2 配的是下降沿（松手才触发），和它的按键有效电平声明不一致——本任务统一改成上升沿，教案在此明确标注差异，避免学生照抄产生困惑。

---

## 3. 新库与配置结构体详解

### 3.1 ★ 本任务新增标准库：`stm32f10x_exti.c`

**这是项目开始以来第一次真正新增库文件**（前四个任务全是零新增）。

| 库文件 | 作用 | 本任务用到的函数 |
|---|---|---|
| `stm32f10x_exti.c` | 管理 EXTI 线的触发方式、中断使能、挂起标志 | `EXTI_Init()`、`EXTI_GetITStatus()`、`EXTI_ClearITPendingBit()` |

注意：`GPIO_EXTILineConfig()` 虽然和中断有关，但它属于**已经挂着的 `stm32f10x_gpio.c`**（AFIO 相关函数归在 GPIO 库里），不是新库。`NVIC_Init()` 属于 `misc.c`，也已挂。AFIO 时钟通过 `RCC_APB2PeriphClockCmd(RCC_APB2Periph_AFIO, ...)` 开启，属于 `rcc.c`。

> 一句话：**新增的库只有 1 个 `stm32f10x_exti.c`，其余都是复用已挂的库函数。**

### 3.2 `NVIC_InitTypeDef` 逐字段

```c
NVIC_InitTypeDef NVIC_InitStructure;
NVIC_PriorityGroupConfig(NVIC_PriorityGroup_1);   /* 先定分组 */

NVIC_InitStructure.NVIC_IRQChannel                   = KEY1_INT_EXTI_IRQ;  /* 哪个中断 */
NVIC_InitStructure.NVIC_IRQChannelPreemptionPriority = 1;  /* 抢占优先级 */
NVIC_InitStructure.NVIC_IRQChannelSubPriority        = 1;  /* 子优先级 */
NVIC_InitStructure.NVIC_IRQChannelCmd                = ENABLE; /* 使能 */
NVIC_Init(&NVIC_InitStructure);
```

### 3.3 `EXTI_InitTypeDef` 逐字段

```c
EXTI_InitStructure.EXTI_Line    = KEY1_INT_EXTI_LINE;      /* EXTI_Line0 */
EXTI_InitStructure.EXTI_Mode    = EXTI_Mode_Interrupt;     /* 中断（另一个是事件） */
EXTI_InitStructure.EXTI_Trigger = EXTI_Trigger_Rising;     /* 上升沿 */
EXTI_InitStructure.EXTI_LineCmd = ENABLE;                  /* 使能 */
EXTI_Init(&EXTI_InitStructure);
```

`EXTI_Mode_Interrupt` 和 `EXTI_Mode_Event` 的区别：前者产生中断调用 ISR，后者只产生硬件事件（用于唤醒 DMA 等），本任务必须用 Interrupt。

### 3.4 配置四步（缺一不可）

| 步骤 | 代码 | 漏了会怎样 |
|---|---|---|
| ① 开时钟 | `RCC_APB2PeriphClockCmd(GPIOA \| AFIO, ENABLE)` | 中断根本不工作 |
| ② 配 GPIO 输入 | `GPIO_Init(..., GPIO_Mode_IN_FLOATING)` | 电平读不到 |
| ③ AFIO 映射 | `GPIO_EXTILineConfig(GPIO_PortSourceGPIOA, GPIO_PinSource0)` | EXTI 不知道看哪个脚 |
| ④ 使能 EXTI + NVIC | `EXTI_Init()` + `NVIC_Init()` | 中断不会触发 |

---

## 4. 分模块代码讲解

### 4.1 `User/exti/bsp_exti.h` —— 把硬件映射收敛成宏

```c
#define KEY1_INT_GPIO_PORT       GPIOA
#define KEY1_INT_GPIO_CLK        (RCC_APB2Periph_GPIOA | RCC_APB2Periph_AFIO)
#define KEY1_INT_GPIO_PIN        GPIO_Pin_0
#define KEY1_INT_EXTI_PORTSOURCE GPIO_PortSourceGPIOA
#define KEY1_INT_EXTI_PINSOURCE  GPIO_PinSource0
#define KEY1_INT_EXTI_LINE       EXTI_Line0
#define KEY1_INT_EXTI_IRQ        EXTI0_IRQn

#define KEY2_INT_EXTI_LINE       EXTI_Line13
#define KEY2_INT_EXTI_IRQ        EXTI15_10_IRQn   /* 注意不是 EXTI13_IRQn */
```

**最容易错的一行**：KEY2 是 PC13，但中断通道叫 `EXTI15_10_IRQn`——STM32 没有 `EXTI13_IRQn` 这个名字。

### 4.2 `User/exti/bsp_exti.c` —— 配置链路

`EXTI_Key_Config()` 按 3.4 的四步走完，KEY1 和 KEY2 各配一遍。`NVIC_Configuration()` 是 static 函数，只在本文件调用。

### 4.3 `main.c` 里的 ISR —— 三原则

```c
static volatile uint8_t s_key1_pressed = 0;
static volatile uint8_t s_key2_pressed = 0;

void EXTI0_IRQHandler(void)
{
    if (EXTI_GetITStatus(KEY1_INT_EXTI_LINE) != RESET)
    {
        s_key1_pressed = 1;                         /* ① 只置标志 */
        EXTI_ClearITPendingBit(KEY1_INT_EXTI_LINE);  /* ② 清挂起标志 */
    }
}
```

**ISR 三原则**：

1. **短小**：只置标志，不 `Delay()`、不 `printf()`、不做复杂计算。任务 4 的"按键期间系统停摆"在中断里会更严重——中断里死等，连更高优先级的中断都进不来。
2. **清标志**：`EXTI_ClearITPendingBit()` 必须调用，否则退出 ISR 后挂起位仍为 1，会无限重进中断。
3. **volatile**：标志在 ISR 和主循环之间共享， volatile 告诉编译器"这变量随时会被异步修改，别优化到寄存器里"。

**为什么 ISR 写在 main.c？** 本模板的 `stm32f10x_it.c` **没有挂进 Keil 工程**（实测工程分组里没有它）。写在那里不会被编译链接，中断来了也进不去。知识库卡片 `kp-stm32-exti-nvic` 说"ISR 在 it.c 中实现"是 ST 标准工程的惯例，本模板情况特殊——教案以工程实际配置为准。

### 4.4 定时机制不变：500ms 拆成 5×100ms

```c
#define DELAY_SLICES  5

for (slice = 0; slice < DELAY_SLICES; slice++)
{
    Delay(DELAY_SHORT);          /* ~100ms，还是任务 2 的空循环 */

    if (s_key1_pressed) { s_key1_pressed = 0; led_show = !led_show; }
    if (s_key2_pressed) { s_key2_pressed = 0; /* 响停切换 */ }
}
```

**设计说明**（老丁特别要求：定时器还没讲，定时不动）：

- 延时函数还是 `Delay()`，参数还是任务 2 的宏，**没有任何定时器代码**
- 只是把原来一整块 `Delay(0x3C0000)`（≈500ms）换成 5 次 `Delay(0xC0000)`（≈100ms），总时长不变
- 每段之间插入检查点，于是按键响应从最坏 500ms 降到最坏 100ms

这就是**"长任务要可打断"**的设计思想：不是等整件事做完才响应外部事件，而是在安全的地方分段检查。到了 FreeRTOS 阶段，`vTaskDelay()` 会让出 CPU，连这种拆分都不需要了。

---

## 5. 库变化对比（★ 每个新项目必做，本次首次有新增）

对比基准：任务 4（`projects/task04-key-polling/`）

| 对比项 | 任务 4 | 任务 5 | 变化 |
|---|---|---|---|
| FWLB 分组 | misc.c / gpio.c / rcc.c | **+ stm32f10x_exti.c** | **★ 新增 1 个库** |
| CMSIS 分组 | core_cm3.c / stm32f10x.c / system_stm32f10x.c | 完全相同 | 零新增 |
| `Libraries/FWlib/src/` | 23 个 `.c` | 23 个 `.c`（磁盘上一直有 exti.c） | 磁盘数量不变 |
| USER 分组 | main.c / led / delay / **key** / beep | main.c / led / delay / **exti** / beep | 自写模块 `bsp_key.c` → `bsp_exti.c` |
| IncludePath | `User\key` | `User\exti` | 换成新模块目录 |

### 新增库文件的作用（逐个点名）

**`stm32f10x_exti.c`**（ST 官方标准库，路径 `Libraries/FWlib/src/stm32f10x_exti.c`）

| 函数 | 作用 | 本任务调用位置 |
|---|---|---|
| `EXTI_Init()` | 配置 EXTI 线的触发沿、中断/事件模式、使能 | `bsp_exti.c` 的 `EXTI_Key_Config()` |
| `EXTI_GetITStatus()` | 读挂起寄存器，判断是哪条线触发的 | 两个 ISR 开头 |
| `EXTI_ClearITPendingBit()` | 清挂起标志，防止重复进入中断 | 两个 ISR 末尾 |

**没有新增但关键的库函数**：`GPIO_EXTILineConfig()` 属于已挂的 `stm32f10x_gpio.c`（负责 AFIO 映射），`NVIC_Init()` 属于已挂的 `misc.c`（负责中断优先级），`RCC_APB2PeriphClockCmd(..., AFIO, ...)` 属于已挂的 `stm32f10x_rcc.c`。

> **库文件 vs 自写模块**：USER 分组里 `bsp_key.c` 换成 `bsp_exti.c` 是**自写模块替换**，不算库变化；FWLB 分组多出的 `stm32f10x_exti.c` 才是**真正的库新增**。编译日志 `compiling stm32f10x_exti.c...` 就是实证。

---

## 6. 编译验证与机器码证据

```
Build target 'Task05_ExtiKey'
compiling stm32f10x_exti.c...          ← 新库确实被编译
compiling bsp_exti.c...
"..\..\Output\Task05_ExtiKey.axf" - 0 Error(s), 0 Warning(s).
```

hex：`Output/Task05_ExtiKey.hex`（6703 字节，17:44 生成，Create HEX File 已勾）

### 反汇编实证

**① ISR 短小规范**——`EXTI0_IRQHandler` 全程只有 7 条指令：

```asm
0x08000200  PUSH  {r4,lr}
0x08000202  MOVS  r0,#1
0x08000204  BL    EXTI_GetITStatus        ; 判断是不是 EXTI0
0x08000208  CBZ   r0,0x8000214            ; 不是就退出
0x0800020c  LDR   r1,=0x20000000          ; s_key1_pressed 地址
0x0800020e  STRB  r0,[r1,#0]              ; ★ 只置标志
0x08000210  BL    EXTI_ClearITPendingBit  ; ★ 清挂起位
0x08000214  POP   {r4,pc}
```

**② 共享标志在 SRAM**——`s_key1_pressed @ 0x20000000`、`s_key2_pressed @ 0x20000001`，两个字节，volatile 保证主循环每次都从内存读。

**③ 主循环的 5 段检查点**：

```asm
BL   EXTI_Key_Config        ; 配置中断
...
BLX  r0                    ; 点当前颜色
MOV  r0,#0xc0000            ; ★ 100ms（不是 500ms 了）
BL   Delay
LDRB r0,[0x20000000]        ; ★ 读 KEY1 标志
LDRB r0,[0x20000001]        ; ★ 读 KEY2 标志
... 循环 5 次 = 500ms 总时长不变
```

---

## 7. 踩坑表

| 坑 | 现象 | 处理 |
|---|---|---|
| 忘开 AFIO 时钟 | 中断完全不触发 | `RCC_APB2PeriphClockCmd()` 里加 `RCC_APB2Periph_AFIO` |
| 忘调 `GPIO_EXTILineConfig()` | 按键变了但 EXTI 没反应 | 必须把 PA0→EXTI0、PC13→EXTI13 映射上 |
| ISR 没清挂起标志 | 进一次中断后无限重进 | ISR 末尾调 `EXTI_ClearITPendingBit()` |
| 标志没加 volatile | Debugging 正常、Release 失灵 | `static volatile uint8_t` |
| ISR 写在 it.c | 中断永远不进 | 本模板 it.c 没挂进工程，ISR 写 main.c |
| ISR 函数名字写错 | 进默认空函数，无反应 | 必须与启动文件向量表名字完全一致 |
| PC13 写成 `EXTI13_IRQn` | 编译不过 | 正确名字是 `EXTI15_10_IRQn` |
| 照抄官方例程 KEY2 下降沿 | 松手才触发，现象怪 | 本任务两键统一上升沿 |
| 下载了旧 hex | 现象毫无变化 | 核对 hex 时间戳晚于最后一次编译 |

---

## 8. 复用映射表

| 本任务知识点 | 复用来源 | 卡片/讲义 |
|---|---|---|
| 标准库工程结构、库的挂载 | 任务 1 | `kp-stm32-stdlib-project` |
| 空循环延时模块 | 任务 2 `delay/` | 本工程代码（零改动） |
| 8 色函数指针表 | 任务 3 `led/` | 本工程代码（零改动） |
| 蜂鸣器 PA8 高电平响 | 任务 2 `beep/` | 本工程代码（零改动） |
| GPIO 输入配置、有效电平 | 任务 4 | 本工程对比 |
| EXTI → NVIC → ISR 完整链路 | **本章新增** | `kp-stm32-exti-nvic`（注意 ISR 位置差异） |
| CM3 中断响应过程 | **本章新增** | 《CM3 权威指南》§7/§9 |

---

## 9. 课堂节奏建议

| 时间 | 内容 |
|---|---|
| 10 min | 生活类比讲轮询 vs 中断；复现任务 4 的"慢" |
| 25 min | **中断原理六步链路**、向量表、压栈/出栈、NVIC 优先级分组、EXTI 线规则（本章核心） |
| 15 min | 讲新库 `stm32f10x_exti.c` + NVIC/EXTI 两个结构体 + 配置四步 |
| 15 min | 写 `exti/` 模块、main.c 的 ISR、500ms 拆分设计 |
| 10 min | 编译、库变化对比、反汇编看 ISR、下载验现象 |

### 验收标准

1. 编译 **0 Error / 0 Warning**；hex 时间戳晚于最后一次编译。
2. KEY1/KEY2 功能与任务 4 相同，但**响应更快、按住键系统不卡死**。
3. 学生能画出并口述中断六步链路，能说清抢占优先级与子优先级的区别。
4. 能回答：为什么要清挂起标志？标志为什么要加 volatile？本工程 ISR 为什么不写在 it.c？
5. 能指出本任务相对任务 4 **新增了哪个库文件**、作用是什么。

---

> **板书收尾**：
> **轮询 = 我去看；中断 = 它叫我。**
> **六步链路：电平变化 → EXTI 挂起 → NVIC 裁决 → 压栈取向量 → ISR 置标志+清标志 → 出栈返回**
> **ISR 三原则：短、清标志、volatile**
> **库变化：新增 stm32f10x_exti.c（EXTI 线配置/触发沿/挂起标志）**
> **定时没变：500ms = 5×100ms，长任务要可打断**
