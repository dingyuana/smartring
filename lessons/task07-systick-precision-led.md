# 任务 7 · SysTick 精确时基控制 LED

> 工程：`projects/task07-systick-led/`
> hex：`projects/task07-systick-led/Output/Task07_SysTickLED.hex`
> 课时：2 课时
> **重排说明**：本任务原为「DHT11 温湿度采集」，因空循环延时精度不足（实测 `Delay_us(1)` 实为 1.68us）导致 DHT11 读失败，已延后为**任务 8**。本任务先建立精确时基，任务 8 再回来做 DHT11。

---

## 1. 教学目标

用 CM3 内核自带的 **SysTick 定时器**产生 10us 精确节拍，让 LED 8 色循环每色**精确 500ms**——与任务 3 的空循环版形成直接对比，让学生亲眼看到「估出来的时间」和「硬件算出来的时间」差别在哪。

| 维度 | 任务 3（空循环） | 本任务（SysTick） |
|---|---|---|
| 时基来源 | `for` 空循环，靠经验值 `DELAY_COLOR=0x3C0000` | SysTick 24 位递减计数器，时钟 = 72MHz |
| 500ms 实长 | 随主频/优化等级漂移，无人能保证 | `Delay_ms(500)` = 50000 节拍 × 10us，**由硬件决定** |
| 换主频后果 | 全部节奏参数要重新标定 | 改 `SystemCoreClock` 即可，公式自动算 |
| 换优化等级后果 | 循环被优化 → 时长缩水 | 无影响（不靠指令周期计时） |
| 代码接口 | `Delay(nCount)` 传循环次数 | `Delay_us(us)` / `Delay_ms(ms)` 传真实时间单位 |

---

## 2. 为什么先讲定时器再讲 DHT11（★ 教学决策）

原始课程 CH04 就是「SysTick 精确延时 + LED 三色轮流亮 1 秒」，本任务沿用这个经典顺序。之前把 DHT11 排在前面是安排失误——DHT11 的 40us 判位窗口本质上需要精确时基，用空循环注定要翻车（任务 8 教案 3.3 节有完整复盘）。

**知识库复用**：`kp-stm32-systick-tick` 卡片明确写了三条，本任务全部落地：
1. `SysTick_Config(SystemCoreClock/100000)` 产生 10us 中断
2. ISR 里递减全局 `TimingDelay`，主循环忙等归零
3. `TimingDelay` **必须 volatile**，否则优化后死循环
4. FreeRTOS 接管 SysTick 后裸机延时函数要改造

---

## 3. SysTick 原理（★ 本章核心）

### 3.1 它是什么

SysTick 是 **Cortex-M3 内核自带**的 24 位递减计数器，不是 STM32 的外设——所以：
- **不需要开 RCC 时钟**（不像 GPIO/USART 要 `RCC_APB2PeriphClockCmd`）
- **不占标准库文件**：`SysTick_Config()` 是 `core_cm3.h` 里的 `static __INLINE` 函数，编译后内联展开（反汇编验证：`SysTick_Config` 符号出现 **0 次**）
- 挂载在 NVIC 中，`SysTick_Config()` 内部自动把优先级设为最低（`(1<<__NVIC_PRIO_BITS)-1`）

### 3.2 10us 节拍怎么算出来

```c
#define SYSTICK_RELOAD  (SystemCoreClock / 100000UL)   /* 72MHz / 100000 = 720 */
SysTick_Config(SYSTICK_RELOAD);   /* LOAD=719, 每 720 个时钟周期中断一次 */
```

`t = 720 × (1/72MHz) = 10us`。系统时钟改了，`SystemCoreClock` 自动跟着变，公式不用改。

**为什么不用 1us 节拍？** 72MHz 下 1us 中断 = 每秒 **100 万次**，ISR 压栈出栈开销占 15%+，还会频繁打断 USART 接收（115200 波特率每字节仅 87us）。10us 节拍每秒 10 万次，开销可忽略，对 LED 500ms 和 DHT11 的 40us 判位都够用——原课程与野火例程都用这个档位。

### 3.3 精确延时实现

```c
static __IO uint32_t s_timing_delay = 0;   /* ★ volatile：ISR 写、主循环读 */

void SysTick_Init(void)
{
    SysTick_Config(SYSTICK_RELOAD);
}

void Delay_us(uint32_t nus)
{
    s_timing_delay = (nus + 9UL) / 10UL;   /* 10us 节拍，向上取整 */
    while (s_timing_delay != 0) {}
}

void TimingDelay_Decrement(void)   /* 在 SysTick_Handler 中调 */
{
    if (s_timing_delay != 0) s_timing_delay--;
}
```

**volatile 为什么必须加**：`s_timing_delay` 在 ISR 里被修改，主循环里反复读。不加 volatile，编译器会把它优化进寄存器，主循环永远看不到 ISR 的更新 → **死循环**。这是知识库卡片点名的头号坑。

**接口一致性**：`Delay_us()` / `Delay_ms()` 签名与任务 8 空循环版完全一样——所以任务 8 的 `bsp_dht11.c` 将来切换到本实现时**一个字都不用改**（模块化的价值）。

---

## 4. 三种中断源同场对比（教学亮点）

本工程同时保留四类中断，课堂可直接对比：

| 中断源 | 类型 | 触发条件 | ISR 清标志方式 |
|---|---|---|---|
| SysTick | 内核定时器 | 每 10us 硬件自动 | 无需清（硬件自动重装） |
| EXTI0 / EXTI15_10 | 外部事件 | KEY1/KEY2 上升沿 | 显式 `EXTI_ClearITPendingBit()` |
| USART1 RXNE | 片上外设 | 收到一个字节 | 读 DR 自动清 RXNE |

**ISR 三原则仍然成立**：`SysTick_Handler()` 只有一条 `TimingDelay_Decrement()` 调用（反汇编实测 8 字节），短小、不 printf、不 Delay。

**ISR 落点**：写在 `main.c`。模板里的 `stm32f10x_it.c` 虽有空的 `SysTick_Handler()`，但**未挂进 Keil 工程**——与任务 5/6 同样的处理方式，以工程实际为准（知识库卡片 `kp-stm32-exti-nvic.md` 说"ISR 在 it.c 实现"与模板不符，待修正）。

---

## 5. LED 精准换色

```c
static const ColorFunc color_cycle[] =
{
    LED_RED, LED_GREEN, LED_BLUE, LED_YELLOW,
    LED_PURPLE, LED_CYAN, LED_WHITE, LED_ALL_OFF
};

for (i = 0; i < COLOR_COUNT; i++)
{
    color_cycle[i]();
    Delay_ms(500);      /* 精确 500ms，不再拆 5×空循环 */
    /* 检查中断标志... */
}
```

任务 3 是 `5 × Delay(DELAY_SHORT)` 凑 500ms，本任务一次 `Delay_ms(500)` 即可——代码更短，时长更准。

---

## 6. 库变化对比（相对任务 6）

| 对比项 | 任务 6 | 任务 7 | 变化说明 |
|---|---|---|---|
| FWLB 分组 | misc / gpio / rcc / exti / usart | 同左 | **标准库零新增** |
| CMSIS 分组 | 启动文件 + system_stm32f10x.c | 同左 | 不变 |
| `Libraries/FWlib/src/` 数量 | 23 个 `.c` | 23 个 `.c` | 不变 |
| USER 分组 | main + led + beep + delay + exti + usart | + `bsp_systick.c` | 自写模块，不算库 |
| IncludePath | 含 `..\..\User\SysTick` | 同左 | 模板预留路径首次真正用上 |

**为什么零新增**：SysTick 是内核外设，`SysTick_Config()` 在 `core_cm3.h` 内联，不需要任何 `FWlib/src/*.c`。新增的是**自写模块** `User/systick/bsp_systick.{c,h}`（挂 USER 分组）——严格区分「库文件」与「自写模块」。

---

## 7. 编译实证（Keil UV4 命令行）

```
Build target 'Task07_SysTickLED'
compiling bsp_systick.c...
compiling main.c...
"...\Output\Task07_SysTickLED.axf" - 0 Error(s), 0 Warning(s).
FromELF: creating hex file...
```

hex：`Output/Task07_SysTickLED.hex`（11195 字节，10:32:38 生成，`CreateHexFile=1`）

**反汇编核对**：

| 符号 | 地址 | 说明 |
|---|---|---|
| `SysTick_Handler` | `0x080008e5` | ISR 已链入，仅 8 字节 |
| `SysTick_Init` | `0x080008ed` | 初始化函数已链入 |
| `TimingDelay_Decrement` | `0x080009b9` | 节拍递减已链入 |
| `s_timing_delay` | `0x2000002c`（SRAM） | volatile 计数器 |
| `SysTick_Config` | **未出现** | 证实是 CMSIS 内联，不占库 |

---

## 8. 踩坑表

| 坑 | 后果 | 规避 |
|---|---|---|
| `TimingDelay` 不加 volatile | 编译器优化进寄存器 → 主循环死等 | `static __IO uint32_t` |
| 用 1us 节拍 | 每秒 100 万次中断，开销 15%+，打断串口 | 10us 节拍（720 ticks） |
| ISR 写在 `stm32f10x_it.c` | 该文件未挂工程，中断不响应 | ISR 写 `main.c` |
| 以为 SysTick 要开 RCC 时钟 | 多余代码 | 内核外设，无需 RCC |
| 以为新增了标准库 | 库对比写错 | `SysTick_Config` 是 CMSIS 内联，零库新增 |
| 编译日志读错位置 | 误判告警未修复 | 用 `find -newermt` 找最新 `.build_log.htm` |

---

## 9. 复用映射表

| 知识点/模块 | 来源 | 本任务用法 |
|---|---|---|
| SysTick 10us 节拍 | 知识库 `kp-stm32-systick-tick`、原始课程 CH04、野火例程 19 | 直接引用，不重写 |
| `volatile` 必要性 | 知识库卡片 + 任务 5/6 中断三原则 | 复用同一原理 |
| LED 8 色循环表 | 任务 3 `User/led/` | 零改动复用 |
| 按键/串口中断 | 任务 5/6 `User/exti/`、`User/usart/` | 零改动保留作对照 |
| `printf` 重定向 | 任务 6 `bsp_usart.c` 的 `fputc` | 零改动复用 |
| 空循环延时 | 任务 2/3 `User/delay/` | 保留在工程内作对比，主循环不再调用 |

---

## 10. 课堂安排（2 课时）

| 时间 | 内容 |
|---|---|
| 15 min | 为什么先定时器后 DHT11；空循环 vs 硬件时基对比 |
| 25 min | SysTick 原理、10us 节拍计算、volatile 必要性、CMSIS 内联 |
| 20 min | 写 `bsp_systick.{c,h}` + `SysTick_Handler`；三种中断源对比 |
| 20 min | LED 精准换色改造；编译、反汇编验证 |
| 10 min | 预告任务 8：DHT11 用 SysTick 精确延时重新采集 |

## 11. 实践检验

1. 复位后开机打印 `==== Task07 SysTick precision LED ====`
2. 8 色循环，每色精确 500ms（可用秒表对照任务 3 的漂移版）
3. KEY1 切 LED 开关、KEY2 控蜂鸣器、串口打字回显——三个中断照常工作
4. 用示波器/逻辑分析仪测 LED 翻转周期，应为 500ms ±10us
