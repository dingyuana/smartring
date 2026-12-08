# 任务 8 · DHT11 温湿度采集 + 串口上报上位机

> 课时：3 课时（135 min）——单总线时序是本任务核心难点
> 工程：`projects/task08-dht11-serial-upload/`
> hex：`projects/task08-dht11-serial-upload/Output/Task08_DHT11Serial.hex`
> 前置：任务 6（USART1 中断回显 + printf 重定向）、**任务 7（SysTick 精确时基）**
> 复用卡片：`kp-stm32-dht11`（DHT11 单总线）、`kp-stm32-usart-redirect`（printf 调试通道）、`kp-stm32-systick-tick`（10us 精确节拍）
>
> **【版本说明】本任务曾有两版**：初版用空循环 `Delay_us()`（靠反汇编标定 `US_LOOP_COUNT=6`），烧录验证成功；随后按课程体系"先定时器后 DHT11"的调整，把延时实现换成任务 7 的 SysTick 精确时基（硬件 10us 节拍）。**时序逻辑零改动、验收现象一致**，改动只在延时实现和中断屏蔽方式。教案保留第 3 章空循环踩坑实录作为"为什么需要精确时基"的活教材，第 4/4.5 章讲现行的 SysTick 版。

---

## 0. 本章定位：从「控制」走向「感知」

前六个任务都是 MCU **输出控制**外部设备（蜂鸣器、LED）或**响应事件**（按键、串口字节）。本任务第一次让 MCU **主动读取真实世界的物理量**——温度和湿度。这是智能手环从"玩具"走向"传感器系统"的第一步，也是后面 OneNET 上云的数据源。

技术上的新东西只有一件：**单总线（1-Wire）时序**。它不用时钟线，靠精确控制电平持续时间区分 0 和 1——这是学生第一次体会"代码不只是逻辑，还要卡时间"。

> 板书第一句：**前面我们让引脚"变高变低"，现在要让引脚"在高低之间待精确多久"。**

---

## 1. 任务目标与验收现象

| 项 | 内容 |
|---|---|
| 传感器 | DHT11，**DATA = PE6**（野火指南者板载插座），VCC 3.3V，数据线已有上拉 |
| 采集周期 | **2 秒**（DHT11 要求间隔 >1s，2s 留足恢复时间） |
| 传输格式 | 可读文本：`Temp:25C Humi:60%`，经 USART1 printf 重定向发到 PC |
| 波特率 | 115200 8-N-1（沿用任务 6） |
| 校验 | 校验和 = 前 4 字节之和的低 8 位；失败打印诊断码 `DHT11 err=N`（1=无响应 2=低超时 3=高超时 4=读位超时 5=校验错） |
| 保留功能 | 任务 5/6 的 KEY1 切 LED、KEY2 控蜂鸣器、串口字符回显照常工作 |
| 定时机制 | **现行版用任务 7 的 SysTick 精确时基**（10us 节拍）；初版曾用空循环 `Delay_us()`，见第 3 章历史实录 |

### ⚠ 硬件落点纠偏（课堂必讲）

网上正点原子教程写 **PG11**，那是**战舰版**的接法。野火**指南者**是 **PE6**——本地三份资料一致：
- 裸机例程 `GPIO输入输出—DHT11/User/dht11/bsp_dht11.h`：`GPIOE / GPIO_Pin_6`
- 原始课程 CH10/CH12 的 `dht11.h`：同上
- 知识库卡片 `kp-stm32-dht11`：只讲原理，没写引脚——以本地例程为准

---

## 2. 单总线协议与时序（★ 核心知识）

### 2.1 为什么单总线难

UART/SPI 都有时钟或固定波特率，收发双方靠时钟对齐。DHT11 **只有一根数据线**，没有时钟——靠**电平持续时间**传递信息。所以：

- 主机必须按数据手册**精确控制拉低/拉高多久**
- 从机返回的数据也要靠**测量高电平持续多久**来判断 0 或 1
- 延时不准 → 读数全 0 或校验和错

### 2.2 一次完整通信六步

```
① 主机拉低数据线 ≥18ms（起始信号）
        ↓
② 主机拉高 20~40us，然后切输入模式
        ↓
③ DHT11 拉低 80us 响应，再拉高 80us（准备发数据）
        ↓
④ 连续发 40bit（每 bit 以 50us 低电平开头）
        0 → 高电平 26~28us
        1 → 高电平 70us
        ↓
⑤ 主机收发完切回输出、拉高，释放总线
        ↓
⑥ 校验：湿度整数+湿度小数+温度整数+温度小数 = 校验和（低8位）
```

### 2.3 判位原理：为什么 40us 采样点能区分 0/1

| 位值 | 低电平 | 高电平 | 40us 时电平 |
|---|---|---|---|
| 0 | 50us | 26~28us | 已变低 → 读到 0 |
| 1 | 50us | 70us | 仍是高 → 读到 1 |

**这就是空循环延时的容差来源**：只要采样点落在 28us~70us 之间（比如 40us ±15us），就能正确区分。所以本任务敢用空循环，不用 SysTick。

### 2.4 40bit 数据结构（MSB 先行）

| 字节序 | 含义 | 典型值 |
|---|---|---|
| 第 1 字节 | 湿度整数 | 60 |
| 第 2 字节 | 湿度小数 | 0（DHT11 精度有限，小数常为 0） |
| 第 3 字节 | 温度整数 | 25 |
| 第 4 字节 | 温度小数 | 0 |
| 第 5 字节 | 校验和 | 前四字节和的低 8 位 |

---

## 3. 空循环 us 延时：为什么敢用、怎么标定

### 3.1 决策回顾（老丁拍板）

三个选项摆出来过：
1. **空循环扩展 us 延时** ← 选这个，守住"课程还没讲定时器"的约束
2. SysTick 精确延时（抄本地野火例程）—— 稳定但突破约束，且进 FreeRTOS 后必须删
3. 先空循环失败再换 —— 教学上两种都讲，但没有单一路线清晰

### 3.2 实现与标定

```c
#define US_LOOP_COUNT  ((uint32_t)6)   /* 72MHz/-O1 反汇编实测：6 次 ≈ 1.07us */

void Delay_us(uint32_t nus)
{
    /* nus 形参不加 volatile，否则 Delay_ms() 隐式转换触发 #191-D 告警 */
    __IO uint32_t i;        /* ★ volatile 防 -O1/-O2 把内层空循环优化掉 */
    while (nus != 0)
    {
        i = US_LOOP_COUNT;
        while (i != 0) { i--; }
        nus--;
    }
}
```

**标定方法**（课堂演示）：用 IO 翻转 + 示波器测 100us 实际时长，按比例改 `US_LOOP_COUNT`。没有示波器时——**用反汇编数指令周期**，下面就是真实案例。

### 3.3 ★ 踩坑实录：经验值 10 导致 DHT11 一直 `read error`

最初按"10 次 ≈ 1us"的经验值写，烧录后串口一直打印 `DHT11 read error`。不猜接线，直接用 `fromelf -c` 反汇编 `Delay_us` 数周期：

```
0x08000438: LDR  r1,[sp,#0]      ; 2 cycles
0x0800043a: SUBS r1,r1,#1        ; 1 cycle
0x0800043c: STR  r1,[sp,#0]      ; 2 cycles
0x0800043e: LDR  r1,[sp,#0]      ; 2 cycles
0x08000440: CMP  r1,#0           ; 1 cycle
0x08000442: BNE  0x08000438      ; 3 cycles  → 内层 11 cycles/轮
0x08000444: SUBS r0,r0,#1        ; 1 cycle
0x08000446: CMP  r0,#0           ; 1 cycle
0x08000448: BNE  0x08000432      ; 3 cycles  → 外层 11 cycles/次
```

**11 × 10 + 11 = 121 cycles**，72MHz 下 `Delay_us(1)` 实际 **≈1.68us**，比标称慢 68%。灾难性后果：

| 调用 | 意图 | 实际 | 后果 |
|---|---|---|---|
| `Delay_us(30)` 主机拉高 | 20~40us 窗口 | **~50us** | 超出从机响应窗口，DHT11 不应答 |
| `Delay_us(40)` 判位采样 | 40us 区分 0/1 | **~67us** | '1' 的高电平只有 70us，采样卡在悬崖边 → 全读成 0 → 校验和错 |
| `Delay_us(18000)` 起始拉低 | ≥18ms | ~30ms | 这条反而够 |

改成 `US_LOOP_COUNT=6` 后：**11 × 6 + 11 = 77 cycles ≈ 1.07us**，误差 <5%，`MOVS r1,#6` 在反汇编里可直接核对。

**教学价值**：这段就是"空循环延时不可靠"最硬的证据——同一份 C 代码，换优化等级、换主频，实际时长全变。工业项目必须用 SysTick/定时器做时基，本任务只是为了守住"没讲定时器"的约束才故意用空循环。

**另一个编译坑**：`nus` 形参**不能**加 `__IO`——否则 `Delay_ms(18)` 里 `unsigned long → volatile uint32_t` 的隐式转换触发 ARMCC `#191-D: type qualifier is meaningless on cast type` 告警。volatile 只放在内层循环变量 `i` 上（那里才是防优化的关键）。这是任务 2 同款坑的变体。

---

## 4. 中断的副作用：读 DHT11 要屏蔽哪些中断（★ 教学亮点）

本工程有 **4 个中断**：USART1 RXNE、EXTI0、EXTI15_10、**SysTick**（任务 7 新增）。
DHT11 读 40bit 期间如果被打断，us 级时序就乱了。但**不能一刀切关总中断**——这是本版重写的核心矛盾。

### 4.1 初版做法：关总中断（空循环时代可行）

初版用空循环 `Delay_us()`，它不依赖中断，所以可以粗暴地：

```c
__disable_irq();   /* 关总中断（PRIMASK=1），所有可屏蔽中断全停 */
/* ... 读 5 字节 40bit ... */
__enable_irq();    /* 无论成功失败都要开回来（goto dht11_exit 统一出口） */
```

**这是任务 5/6 中断教学的反面补充**：中断让系统响应快，但会**打断严格时序代码**。

### 4.2 ★ 现行版矛盾：关总中断会让 SysTick 延时死锁

换成 SysTick `Delay_us()` 后，`__disable_irq()` **必须删掉**，否则死锁：

```
Delay_us(40)
  → s_timing_delay = 4
  → while (s_timing_delay != 0);   ← 等 SysTick ISR 来递减
  → 但 __disable_irq() 把 SysTick 也关了 → ISR 永不执行 → 死等在这里
```

**关键认知**：延时实现换了，中断策略必须跟着换——这就是"模块化不是完全透明"的边界：接口没变，但**副作用约束**变了。

### 4.3 解法：精细屏蔽（只关会捣乱的，留着干活的）

```c
/* 只屏蔽会插入长 ISR、破坏时序的外设中断 */
NVIC_DisableIRQ(USART1_IRQn);
NVIC_DisableIRQ(EXTI0_IRQn);
NVIC_DisableIRQ(EXTI15_10_IRQn);
/* SysTick 保留——Delay_us() 靠它的 ISR 递减计数 */

/* ... 读 5 字节 40bit ... */

dht11_exit:                          /* 统一出口，成功失败都恢复 */
    NVIC_EnableIRQ(USART1_IRQn);
    NVIC_EnableIRQ(EXTI0_IRQn);
    NVIC_EnableIRQ(EXTI15_10_IRQn);
```

**为什么留 SysTick 不会破坏时序**：它的 ISR 只有一条 `TimingDelay_Decrement()`（反汇编实测 8 字节、<1us），而 DHT11 判位窗口是 28us~70us（见 §2.3），插入 <1us 抖动远在容差内。反倒是 USART/EXTI 的 ISR 更长、且有标志处理，必须屏蔽。

> **教学价值**：从「粗暴关总中断」进化到「按中断的实际影响精细屏蔽」，这是中断章节的进阶案例——工程里不是"全关/全开"二选一，而是看清楚每个中断**在干什么**再决定。
>
> **零库新增**：`NVIC_DisableIRQ/EnableIRQ` 是 `core_cm3.h` 的静态内联函数（第 1515/1502 行），反汇编里直接写 NVIC ICER 寄存器 `0xE000E180`，不占任何 ST 库 `.c`。

### 4.4 其余两个保护（沿用初版）

**超时保护**：所有 `while` 等待都加了超时计数（`DHT11_TIMEOUT=200`）。传感器没插或坏了时不会死等锁死系统——任务 4 讲过 `Key_Scan()` 死等的危害，这里用超时保护避免重演。

**失败诊断码**：每次读取前清 `s_dht11_err`，哪个阶段超时记哪个码，主循环打印 `DHT11 err=N`。现场一眼区分「接线问题（err=1）」和「时序偏移导致校验错（err=5）」，不用猜。

---

## 5. 分模块代码讲解

### 5.1 `User/dht11/bsp_dht11.h` —— 硬件映射收敛成宏

```c
#define DHT11_GPIO_CLK    RCC_APB2Periph_GPIOE
#define DHT11_GPIO_PORT   GPIOE
#define DHT11_GPIO_PIN    GPIO_Pin_6
#define DHT11_Dout_0()    GPIO_ResetBits(DHT11_GPIO_PORT, DHT11_GPIO_PIN)
#define DHT11_Dout_1()    GPIO_SetBits(DHT11_GPIO_PORT, DHT11_GPIO_PIN)
#define DHT11_Dout_IN()   GPIO_ReadInputDataBit(DHT11_GPIO_PORT, DHT11_GPIO_PIN)
```

**动态切换输入输出模式**是单总线的关键：主机发起始信号时是推挽输出（`GPIO_Mode_Out_PP`），读从机数据时切上拉输入（`GPIO_Mode_IPU`）。一个引脚两种角色。

### 5.2 `User/dht11/bsp_dht11.c` —— 读字节与校验

`DHT11_ReadByte()` 按 §2.3 的判位原理逐位读 8 次，MSB 先行（`0x01 << (7-i)`）。
`DHT11_Read_TempAndHumidity()` 按 §2.2 六步走完，最后校验和。

### 5.3 `main.c` —— 2 秒节拍怎么来的（现行 SysTick 版）

```c
#define DELAY_SLICES      5   /* 每种颜色 5×100ms = 500ms（精确） */
#define DHT11_SAMPLE_GAP  4   /* 每 4 种颜色读一次 = 2 秒 */

/* 初始化：所有延时走硬件时基 */
SysTick_Init();

for (i = 0; i < COLOR_COUNT; i++)
{
    color_cycle[i]();                    /* 点当前颜色 */
    for (slice = 0; slice < DELAY_SLICES; slice++)
        Delay_ms(100);                   /* ★ 精确 100ms，替代空循环 Delay(DELAY_SHORT) */
    color_ticks++;
    if (color_ticks >= DHT11_SAMPLE_GAP)  /* 凑够 4×500ms = 2s */
    {
        color_ticks = 0;
        dht_ret = DHT11_Read_TempAndHumidity(&dht11_data);
        /* 成功打印 Temp:xxC Humi:xx%，失败打印 err=N 诊断码 */
    }
}
```

**仍拆 5×100ms 而不是一次 Delay_ms(500)**——为的是每段留检查点处理按键/串口标志，保持响应。不同的是时长由 SysTick 硬件决定，不再随主频/优化等级漂移。

### 5.4 ★ SysTick 重写：改了什么、没改什么（本版核心）

| 文件 | 改动 | 原因 |
|---|---|---|
| `User/systick/bsp_systick.{c,h}` | **新增**（从任务 7 复制） | 提供 10us 精确节拍的 `Delay_us/Delay_ms` |
| `User/delay/bsp_delay.{c,h}` | **移出工程**（文件保留作历史对照） | 空循环版被替代，同名 `Delay_us` 会冲突 |
| `User/dht11/bsp_dht11.c` | 只改 **3 处**：include 换 `bsp_systick.h`、`__disable_irq` → 精细屏蔽、`__enable_irq` → 精细恢复 | 时序逻辑（六步/判位/校验）**一个字没改** |
| `User/dht11/bsp_dht11.h` | 零改动 | 接口不变 |
| `main.c` | include 换 + `SysTick_Init()` + `SysTick_Handler()` + `Delay`→`Delay_ms` | 接入新时基 |
| `.uvprojx` | USER 分组 `bsp_delay.c` → `bsp_systick.c` | IncludePath 的 `User\SysTick` 是模板预留，路径字符串不变 |

> **模块化的回报就在这里**：`bsp_dht11.c` 只调用 `Delay_us()`，不关心它靠空循环还是硬件实现。换实现时驱动层只动了中断屏蔽（那是接口的**副作用约束**，不是接口本身）——学生亲眼看到"接口稳定、实现可换"的价值。
>
> **对比实验**：把本工程和初版（空循环 `US_LOOP_COUNT=6`）各自烧录，DHT11 读数稳定性一致（都成功）；但换优化等级或主频时，空循环版会失准（§3.3 实证 1.68us），SysTick 版不受影响。

---

## 6. 库变化对比（★ 每个新项目必做）

对比基准：任务 6（`projects/task06-usart-echo/`）

| 对比项 | 任务 6 | 任务 8 | 变化 |
|---|---|---|---|
| FWLB 分组 | misc / gpio / rcc / exti / **usart** | 完全相同 | **零新增** |
| CMSIS 分组 | core_cm3 / stm32f10x / system_stm32f10x | 完全相同 | 零新增 |
| `Libraries/FWlib/src/` | 23 个 `.c` | 23 个 `.c` | 磁盘数量不变 |
| USER 分组 | main / led / delay / exti / beep / usart | delay 换成 **bsp_systick.c**，+ **bsp_dht11.c** | 自写模块一换一增 |
| IncludePath | `..\..\User\usart` 等 10 条 | + `..\..\User\dht11`（`User\SysTick` 模板已预留） | 加 1 条 |

### 为什么标准库零新增？

DHT11 是**单总线传感器，没有专用外设**——靠普通 GPIO 翻转电平实现时序。用到的库函数：
- `GPIO_Init()` / `GPIO_SetBits()` / `GPIO_ResetBits()` / `GPIO_ReadInputDataBit()` → 全属已挂的 `stm32f10x_gpio.c`
- `RCC_APB2PeriphClockCmd()` → 已挂的 `stm32f10x_rcc.c`
- `printf()` 重定向 → 任务 6 已建好的 `User/usart/bsp_usart.c`
- `SysTick_Config()` / `NVIC_DisableIRQ()` / `NVIC_EnableIRQ()` → **全是 `core_cm3.h` 的 CMSIS 内联函数**（反汇编证据见下），不占 ST 库 `.c`

> **库文件 vs 自写模块**：USER 分组的 `bsp_dht11.c`、`bsp_systick.c` 都是**我们写的模块**，不算库变化；FWLB 分组没多任何 ST 官方 `.c`，所以**标准库零新增**（和初版、任务 2/3/4 一致）。注意"多了 .c 文件"不等于"库增加"——本版甚至还少了一个（空循环 `bsp_delay.c` 移出工程）。

---

## 7. 编译验证与机器码证据

```
Build target 'Task08_DHT11Serial'
compiling bsp_systick.c...     ← 新增精确时基模块
compiling bsp_dht11.c...       ← 精细屏蔽版
"...\Output\Task08_DHT11Serial.axf" - 0 Error(s), 0 Warning(s).
```

hex：`Output/Task08_DHT11Serial.hex`（**14361 字节**，11:00 SysTick 重写版重新编译，`CreateHexFile=1`；比空循环版 13617 多约 744 字节 = SysTick 模块代码）

### 符号表实证（SysTick 重写版）

| 符号 | 地址 | 说明 |
|---|---|---|
| `DHT11_Read_TempAndHumidity` | `0x08000349` | DHT11 主读函数已链入 |
| `Delay_us` | `0x08000489` | **SysTick 精确延时**（不再是空循环，符号表里空循环 `Delay` 计数为 0） |
| `Delay_ms` | `0x08000475` | 由 Delay_us 复用，2 秒节拍用 |
| `SysTick_Handler` | `0x08000bad` | 8 字节极短 ISR，只递减计数 |
| `s_timing_delay` | `0x2000002c` | volatile 节拍计数器，跨 ISR/主循环共享 |
| `USART1_IRQHandler` | `0x08000d24` | 串口中断保留 |
| `SysTick_Config` / `NVIC_DisableIRQ` | 内联展开 | 符号表无独立函数体，证实 CMSIS 内联、零库新增 |

### ★ 精细屏蔽的反汇编实证

```
0x0800037c  BL NVIC_DisableIRQ     ← DHT11 读数据前，连续 3 次
0x08000382  BL NVIC_DisableIRQ
0x08000388  BL NVIC_DisableIRQ
0x08000456  BL NVIC_EnableIRQ      ← dht11_exit 统一出口，连续 3 次恢复
0x0800045c  BL NVIC_EnableIRQ
0x08000462  BL NVIC_EnableIRQ
NVIC_DisableIRQ 内部: LDR r2,[pc,#8] = 0xE000E180   ← 写 NVIC ICER 禁能寄存器
```

### ⚠ 日志踩坑（已记录进 Skill 的 tech-facts）

UV4 命令行 `-o` 写的日志**实际落在工程目录** `Project/RVMDK(uv4)/` 下，权威构建日志是 `Output/Task08_DHT11Serial.build_log.htm`。**教训：编译后按时间戳找最新日志，确认读的是本次构建**，别读工程根的旧文件。

---

## 8. 踩坑表

| 坑 | 现象 | 处理 |
|---|---|---|
| 照抄网上 PG11 | 传感器无响应，读数全 0 | 指南者是 **PE6**，以本地例程为准 |
| 延时形参加 `__IO` | `#191-D` 告警 | `__IO` 只放内层循环变量 `i`，形参用普通 `uint32_t` |
| 读数据期间没屏蔽中断 | 偶发校验和错、读数乱跳 | 屏蔽 USART1/EXTI0/EXTI15_10（现行版）或关总中断（空循环初版） |
| 换了 SysTick 仍用 `__disable_irq()` | **死锁**——SysTick 被关，`Delay_us()` 等不到 ISR 递减 | 改精细屏蔽，保留 SysTick（见 §4.2） |
| 屏蔽了中断忘恢复 | 后续串口/按键全部失灵 | 统一出口 `goto dht11_exit`，3 个 `NVIC_EnableIRQ()` 必执行 |
| while 等待没超时 | 传感器没插时系统死锁 | 加 `DHT11_TIMEOUT` 计数，超时返回失败 |
| 采样太频繁（<1s） | DHT11 不响应 | 2 秒周期，留足恢复时间 |
| 串口助手波特率不对 | 输出乱码 | 115200 8-N-1 |
| 复制工程带旧 hex/旧日志 | 下载了旧程序，现象没变化 | 复制后删 Output/* 和旧 build.log，核对 hex 时间戳 |
| 读错编译日志 | 误以为告警没修掉 | 日志在工程目录 `Project/RVMDK(uv4)/`，核对时间戳 |

---

## 9. 复用映射表

| 本任务知识点 | 复用来源 | 卡片/讲义 |
|---|---|---|
| 标准库工程结构、库的挂载 | 任务 1 | `kp-stm32-stdlib-project` |
| 空循环延时模块（初版，已移出工程） | 任务 2 `delay/` | 本工程 `bsp_delay.c`（历史对照） |
| **SysTick 精确时基 `Delay_us/Delay_ms`** | **任务 7** | `kp-stm32-systick-tick` + 本工程 `bsp_systick.c` |
| 8 色函数指针表（作节拍背景） | 任务 3 `led/` | 本工程代码（零改动） |
| 蜂鸣器 PA8 高电平响 | 任务 2 `beep/` | 本工程代码（零改动） |
| EXTI 中断按键 | 任务 5 | `kp-stm32-exti-nvic` |
| USART1 + printf 重定向 | 任务 6 | `kp-stm32-usart-redirect` |
| DHT11 单总线时序、40bit 数据、校验和 | **本章新增** | `kp-stm32-dht11` |
| 精细中断屏蔽（按影响关中断、保留时基） | **本章新增（中断章节进阶案例）** | 本工程 `bsp_dht11.c` §4.3 |

---

## 10. 课堂节奏建议

| 时间 | 内容 |
|---|---|
| 10 min | 从"控制"到"感知"的定位；DHT11 硬件落点纠偏（PE6 vs PG11） |
| 25 min | **单总线协议六步**、判位原理（40us 采样点）、40bit 数据结构与校验和（本章核心） |
| 12 min | **空循环踩坑复盘**（§3.3 的 1.68us 实证）——为什么必须换精确时基 |
| 18 min | 写 `dht11/` 模块、精细中断屏蔽（§4）、超时保护；main.c 的 SysTick 2 秒节拍 |
| 12 min | 编译、库变化对比（零新增）、串口助手实测温湿度输出 |

### 验收标准

1. 编译 **0 Error / 0 Warning**；hex 时间戳晚于最后一次编译，读的日志是本次构建。
2. 串口助手每 2 秒收到一行 `Temp:xxC Humi:xx%`；用手捂传感器能看到温度上升。
3. 拔掉 DHT11 时打印 `DHT11 err=1`（无响应）且不死锁；插回后自动恢复并打印 `Temp:... Humi:...`。
4. 学生能画出并口述单总线六步，能解释 40us 采样点为什么能区分 0/1。
5. 能回答：为什么读 DHT11 要屏蔽 USART/EXTI 却**保留 SysTick**？（答：Delay_us 靠 SysTick ISR 递减，关它会死锁；SysTick ISR <1us 抖动在判位容差内）
6. 能解释换 SysTick 后 `bsp_dht11.c` 为什么只改了中断屏蔽、时序逻辑没动——模块化的价值。
7. 能指出本任务相对任务 6 **标准库零新增**，新增的是自写模块 `bsp_dht11.c` + `bsp_systick.c`。

---

> **板书收尾**：
> **单总线 = 一根线 + 精确时间：拉低18ms起始，40us采样判位。**
> **40bit：湿度整数/小数 + 温度整数/小数 + 校验和。**
> **时序靠 SysTick 硬件 10us 节拍——不再估空循环；volatile 计数器跨 ISR 共享。**
> **屏蔽中断要精细：关会捣乱的 USART/EXTI，留着干活的 SysTick（关它=死锁）。**
> **接口稳定、实现可换：换时基只改中断屏蔽，bsp_dht11.c 时序逻辑零改动。**
> **库变化：标准库零新增（SysTick/NVIC 都是 CMSIS 内联）；新增自写模块 bsp_dht11.c + bsp_systick.c。**
