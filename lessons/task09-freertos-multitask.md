# 任务 9 · FreeRTOS 多任务并行（蜂鸣器 / 按键 / UART / DHT11 / LED）

> 课时：4 课时（180 min）——课程分水岭：从裸机 super-loop 转向 RTOS 调度器
> 工程：`projects/task09-freertos-multitask/`
> hex：`projects/task09-freertos-multitask/Output/Task09_FreeRTOSMulti.hex`
> 前置：任务 8（DHT11 + SysTick 精确时基）、任务 7（SysTick）
> 复用卡片：`kp-stm32-freertos-port`（移植要点）、`kp-stm32-task-stack`、`kp-stm32-task-priority`、`kp-stm32-stack-highwater`
> 复用讲义：`教程中心/courses/stm32-smartband-training/06-FreeRTOS移植-从裸机到多任务.md`（第四、五节）

---

## 0. 本章定位：从「一个循环」到「五个执行线程」

前八个任务都是裸机：`main()` 里一个 `while(1)`，所有事顺序做。任一 `Delay()` 阻塞，全部停摆。本章跨过课程最关键的分水岭：**移植 FreeRTOS v9.0.0，把主循环拆成 5 个独立任务**，由调度器按优先级抢占调度。

> 板书第一句：**裸机是一个厨师 sequential 做五道菜；RTOS 是五个厨师共用厨房——等水烧开时，别人接着干活。**

---

## 1. 任务目标与验收现象

| 项 | 内容 |
|---|---|
| RTOS | FreeRTOS v9.0.0（本地 `1-FULL CODE/FreeRTOSv9.0.0`），动态创建、`heap_4.c` |
| 系统节拍 | `configTICK_RATE_HZ=1000` → 1ms tick，由 `vTaskStartScheduler()` 重配 SysTick |
| 任务数 | **5 个业务任务** + 1 个启动任务（创建完自删）+ Idle Task |
| 通信 | 3 个队列（key/dht/beep）+ 1 个互斥量（保护 printf） |
| 现象 | LED 8 色每色 500ms 循环；KEY1 切 LED 显示开关；KEY2 切蜂鸣器；每 2 秒串口上报温湿度；打字原样回显——**四件事同时进行，互不拖累** |
| 波特率 | 115200 8-N-1（沿用任务 6） |

---

## 2. 裸机困境 vs RTOS 方案（★ 认知起点）

### 2.1 裸机 super-loop 的四个病

任务 8 的 `main()`：
```c
while (1) {
    LED 换色 → Delay 500ms;
    按键扫描;
    UART 回显;
    DHT11 读 40bit（关中断 + 时序等待）;
}
```

| 病 | 表现 |
|---|---|
| 阻塞传染 | DHT11 读一次卡住几 ms，LED 颜色就晚几 ms |
| 响应不确定 | 按键响应延迟取决于循环里其它任务的执行时间 |
| 优先级无法表达 | 紧急事件（串口数据）不能打断低优先级活儿 |
| 代码耦合 | 每个功能自己管理时间，互相干扰 |

### 2.2 RTOS 的解法

| 机制 | 作用 |
|---|---|
| 任务 Task | 每个任务有独立栈和上下文，看起来独占 CPU |
| 调度器 Scheduler | 按优先级抢占，高优先级可打断低优先级 |
| Tick（SysTick 1ms） | 系统心跳，驱动 `vTaskDelay` |
| 阻塞原语 | `vTaskDelay`/队列——等待时主动让出 CPU |
| 同步机制 | 队列、互斥量——任务间安全通信 |

**关键认知**：`vTaskDelay(500)` 让任务进阻塞态，CPU 立刻去跑别的任务；裸机 `Delay_ms(500)` 是让 CPU 空转 500ms。**延时不占 CPU**——这是效率跃升的根源。

### 2.3 任务四状态

| 状态 | 含义 | 转换 |
|---|---|---|
| 就绪 Ready | 具备运行条件，等调度 | 创建后、阻塞结束 |
| 运行 Running | 正占 CPU | 被调度器选中 |
| 阻塞 Blocked | 等时间或事件 | `vTaskDelay`、等队列/信号量 |
| 挂起 Suspended | 显式暂停 | `vTaskSuspend` |

---

## 3. FreeRTOS 移植：三层源码 + 关键配置（★ 教学难点）

### 3.1 源码三层结构

从 `template-freeRTOS点亮LED/FreeRTOS/` 复制到工程的 `FreeRTOS/` 目录：

| 层次 | 路径 | 挂进工程的文件 |
|---|---|---|
| 核心层 | `FreeRTOS/src/` | tasks.c / queue.c / list.c / timers.c / event_groups.c / croutine.c（**6 个**） |
| 头文件 | `FreeRTOS/include/` | FreeRTOS.h / task.h / queue.h / semphr.h 等（只加 IncludePath，不编译） |
| 移植层 | `FreeRTOS/port/` | `MemMang/heap_4.c` + `RVDS/ARM_CM3/port.c`（2 个） |

IncludePath 加两条：`..\..\FreeRTOS\include`、`..\..\FreeRTOS\port\RVDS\ARM_CM3`

### 3.2 FreeRTOSConfig.h 关键宏（本工程实测值）

| 宏 | 值 | 含义 |
|---|---|---|
| `configUSE_PREEMPTION` | 1 | 抢占式调度 |
| `configTICK_RATE_HZ` | 1000 | 1ms tick |
| `configMAX_PRIORITIES` | 32 | 优先级 0~31 |
| `configMINIMAL_STACK_SIZE` | 128 | 最小栈（单位：字） |
| `configTOTAL_HEAP_SIZE` | 36×1024 | 堆 36KB |
| `configUSE_MUTEXES` | **1**（本任务从 0 改） | ★ 启用互斥量，否则 `xSemaphoreCreateMutex` 链不上 |
| `configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY` | 5 | ISR 调 API 的优先级门槛 |
| `xPortPendSVHandler` → `PendSV_Handler` | 宏映射 | ★ 把 port.c 的切换handler接到向量表（见 §3.3） |
| `vPortSVCHandler` → `SVC_Handler` | 宏映射 | 同上，启动第一个任务 |

> **优先级方向**：FreeRTOS **数值越大优先级越高**，与 uC/OS-III 相反。本工程 TASK_PRIO_KEY=3 > LED=2，所以按键任务能抢占 LED。

### 3.3 ★ 向量映射：模板工程的隐藏坑

本地两个模板有差异，踩过才知道：

- `template-freertos移植/FreeRTOSConfig.h`：**没有** SVC/PendSV 映射宏，它的 `main.c` 是空的、从没真正跑过
- `template-freeRTOS点亮LED/FreeRTOSConfig.h`：**有**这两行映射（第 303/304 行），才是能跑的基准

```c
#define xPortPendSVHandler  PendSV_Handler
#define vPortSVCHandler     SVC_Handler
```

没有这两行会怎样：启动文件里 `PendSV_Handler` 是 `[WEAK]` 的 `B .`（原地死循环），第一次任务切换就卡死。**反汇编实证**（本工程）：`SVC_Handler@0x08000145`（32 字节）、`PendSV_Handler@0x08000189`（72 字节）——都是 port.c 的真实代码，证明映射生效。

SysTick 则由 `xPortSysTickHandler` 接管：本工程 `main.c` **不再写** `SysTick_Handler`，port.c 内部配置并重配 SysTick。

### 3.4 SysTick 交接仪式（任务 7 的伏笔在这里兑现）

```
裸机：SysTick_Init() → 10us 节拍 → Delay_us/Delay_ms（我们自己的 ISR 递减）
RTOS：vTaskStartScheduler() → 重配 SysTick 为 1ms → port.c 接管 SysTick_Handler
      → 应用再调 Delay_ms 会破坏调度 → 任务用 vTaskDelay，us 时序用 DWT
```

---

## 4. ★ DHT11 的 us 时序：DWT->CYCCNT 方案

### 4.1 为什么 vTaskDelay 不够

DHT11 判位靠 40us 采样点区分 0（高 26~28us）和 1（高 70us）。RTOS tick 是 1ms，`vTaskDelay(1)` 最小就是 1ms——差了 25 倍，完全做不了。

### 4.2 DWT 周期计数器

DWT（Data Watchpoint & Trace）是 CM3 内核调试组件的 32 位向上计数器 `CYCCNT`，记录内核时钟周期数：
- 72MHz 下每 cycle ≈ 13.9ns，1us = 72 cycles
- 不依赖任何中断、不受 RTOS 调度影响、不需要 RCC 时钟、不占标准库文件
- 溢出周期 2^32 / 72MHz ≈ 59.6s（用无符号减法天然处理回绕）

三步使能（`bsp_delay.c` 的 `Delay_Init()`）：
```c
DEM_CR |= (1 << 24);        /* ① 使能 DWT 外设 */
DWT_CYCCNT = 0;             /* ② 清 0 */
DWT_CR |= (1 << 0);         /* ③ 启动计数 */
```

`Delay_us(nus)` 轮询 CYCCNT 差值达到 `nus × 72` 个周期即返回。

### 4.3 接口稳定、实现第三次更换

| 版本 | Delay_us 实现 | bsp_dht11.c 改动 |
|---|---|---|
| 任务 8 初版 | 空循环标定（US_LOOP_COUNT=6） | — |
| 任务 8 重写版 | SysTick ISR 递减 | include 换 + 精细屏蔽 |
| **任务 9（本版）** | **DWT->CYCCNT** | **只把 include 换回 `bsp_delay.h`，时序逻辑零改动** |

> **教学价值**：三次换实现，驱动层时序代码一个字没动——模块化的价值肉眼可见。`Delay_us/Delay_ms` 签名从任务 7 到本版完全不变。

---

## 5. 5 个任务与通信设计（★ 本章核心）

### 5.1 任务清单

| 任务 | 栈（字） | 优先级 | 职责 | 延时方式 |
|---|---|---|---|---|
| AppTaskCreate | 512 | 1 | 建对象/建任务后自删 | — |
| LED_Task | 256 | 2 | 8 色 × 500ms 循环 | `vTaskDelay(500)` |
| Beep_Task | 128 | 2 | 阻塞等 beep 队列，控蜂鸣器 | 队列阻塞 |
| Key_Task | 256 | 3 | 阻塞等 key 队列，转发命令 | 队列阻塞 |
| Uart_Task | 256 | 3 | 阻塞等 dht 队列，printf 上报 | 队列阻塞 + mutex |
| DHT11_Task | 256 | 2 | 2 秒采集，结果发队列 | `vTaskDelay(2000)` + DWT us |

> 栈单位是**字（Word）**，256 字 = 1024 字节。6 个任务栈合计约 1664 字 ≈ 6.5KB，加上队列/互斥量和 Idle，堆 36KB 够用。

### 5.2 三种通信机制各司其职

```c
/* ① 队列：ISR → 任务（按键） */
void EXTI0_IRQHandler(void) {
    KeyMsg_t msg = {1};
    xQueueSendFromISR(g_key_queue, &msg, &xHigherPriorityTaskWoken);
    EXTI_ClearITPendingBit(...);
    portYIELD_FROM_ISR(xHigherPriorityTaskWoken);
}

/* ② 队列：任务 → 任务（温湿度） */
xQueueSend(g_dht_queue, &msg, 0);           /* DHT11_Task */
xQueueReceive(g_dht_queue, &msg, portMAX_DELAY);  /* Uart_Task */

/* ③ 互斥量：保护 printf 共享资源 */
xSemaphoreTake(g_printf_mutex, 100);
printf("Temp:%dC Humi:%d%%\r\n", ...);
xSemaphoreGive(g_printf_mutex);
```

| 机制 | 解决什么问题 |
|---|---|
| 队列 | ISR 与任务解耦（ISR 短、任务干重活）；任务间传数据带缓冲，线程安全 |
| 互斥量 | printf 是全局资源——多任务同时 printf 会字符交错（"TemAtp:..."），mutex 保证整条打印原子 |
| 全局标志 | 单字节状态（LED 开关）在 CM3 上是原子访问，无需加锁——但要讲清适用边界 |

### 5.3 ISR 三原则的 RTOS 版

任务 5 的 ISR 三原则（短、清标志、volatile）在这里升级：
1. **更短**：只做 `xQueueSendFromISR` + 清外设标志，业务逻辑全部丢给任务
2. **FromISR 专用 API**：任务里用 `xQueueSend`，ISR 里必须用 `xQueueSendFromISR`
3. **优先级硬约束**：ISR 调 FreeRTOS API，抢占优先级数值必须 ≥ `configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY`(5)

---

## 6. ★ 中断优先级约束（最容易翻车的隐藏坑）

### 6.1 问题

任务 5~8 的 USART/EXTI 用 `PriorityGroup_1` + 抢占 1。在本工程直接沿用会怎样？

```
configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY = 5
ISR 抢占优先级 = 1  < 5  → 违反约束
```

后果：FreeRTOS 进临界区（关中断到 priority 5）时，优先级 1 的 ISR 仍能打断，去改内核队列数据结构 → HardFault / 数据损坏。

### 6.2 修正

```c
/* bsp_usart.c / bsp_exti.c 的 NVIC 配置 */
NVIC_PriorityGroupConfig(NVIC_PriorityGroup_4);  /* 4 位抢占，0 位子 */
NVIC_InitStructure.NVIC_IRQChannelPreemptionPriority = 6;  /* ≥5，比内核临界区低一级 */
NVIC_InitStructure.NVIC_IRQChannelSubPriority = 0;
```

**记忆口诀**：**数值越大优先级越低**；要调 FreeRTOS API 的 ISR，优先级数值必须 ≥5（即优先级"低于"内核门槛）。

---

## 7. 库变化对比（★ 每个新项目必做）

对比基准：任务 8（`projects/task08-dht11-serial-upload/`）

| 对比项 | 任务 8 | 任务 9 | 变化 |
|---|---|---|---|
| FWLB 分组 | misc / gpio / rcc / exti / usart | 完全相同 | **零新增** |
| CMSIS 分组 | core_cm3 / system_stm32f10x | 完全相同 | 零新增 |
| `Libraries/FWlib/src/` | 23 个 `.c` | 23 个 `.c` | 磁盘数量不变 |
| USER 分组 | main + led / systick / exti / beep / usart / dht11 | systick 换 **delay**，+ app_config + **5 个 task 文件** | 模块重构 |
| IncludePath | 各 User 子目录 | 去掉 `User\SysTick`，+ `User\tasks`、`FreeRTOS\include`、`FreeRTOS\port\RVDS\ARM_CM3` | 加 3 条改 1 条 |
| **新增分组** | 无 | **FreeRTOS/src（6 个 `.c`）+ FreeRTOS/port（2 个 `.c`）** | **+8 个源码文件** |

### 为什么"新增 8 个 .c"不算"标准库增加"？

FWLB 分组（ST 官方 `FWlib/src/*.c`）**一个都没多**——标准库零新增。新增的是两组**第三方/我们自己的源码**：
- `FreeRTOS/src` 6 个 `.c` 是 **FreeRTOS 实时内核源码**（tasks/queue/list/timers/event_groups/croutine），不是 ST 标准库
- `FreeRTOS/port` 2 个 `.c` 是 **RTOS 移植层**（heap_4.c 内存管理 + port.c Cortex-M3 上下文切换）

> **库 vs 源码 vs 自写模块**：ST 库 = FWLB 分组；第三方 FreeRTOS = FreeRTOS 分组；我们写的 = USER 分组。三个来源必须分清——"多了 .c 文件"不等于"库增加"。

### 栈与堆的内存账

| 占用方 | 字节 |
|---|---|
| 6 个任务栈（512+256+128+256+256+256 字 ×4） | ≈ 6.5KB |
| 3 个队列（8×sizeof + 4×sizeof） | ≈ 300 字节 |
| 互斥量 + Idle + 调度器开销 | ≈ 1KB |
| **configTOTAL_HEAP_SIZE** | **36KB**（够用，余量供后续任务） |

---

## 8. 编译验证与机器码证据

```
Build target 'Task09_FreeRTOSMulti'
compiling tasks.c / queue.c / list.c / timers.c / event_groups.c / croutine.c ...
compiling heap_4.c / port.c ...
compiling 5 个 task 文件 ...
"...\Output\Task09_FreeRTOSMulti.axf" - 0 Error(s), 0 Warning(s).
```

hex：`Output/Task09_FreeRTOSMulti.hex`（**36170 字节**，11:21 生成，`CreateHexFile=1`；任务 8 是 14361 字节，增量 = FreeRTOS 内核 + 5 任务）

### 符号表实证

| 符号 | 地址 | 说明 |
|---|---|---|
| `LED_Task` / `Beep_Task` / `Key_Task` / `Uart_Task` / `DHT11_Task` | 0x08000c21 / 0x08000451 / 0x08000aa9 / 0x08001281 / 0x080006dd | 5 个任务全部链入 |
| `vTaskStartScheduler` | `0x08002405` | 调度器入口已链入 |
| `xQueueCreateMutex` | `0x08002611` | 互斥量已启用 |
| `SVC_Handler` / `PendSV_Handler` | `0x08000145` / `0x08000189` | port.c 真实代码，向量映射生效 |
| `Delay_Init` / `Delay_us` | `0x08000709` / `0x08000731` | DWT 精确延时已链入 |
| `SysTick_Init` / `TimingDelay_Decrement` | 符号数 **0** | 裸机 SysTick 模块已彻底移除 |

### 反汇编实证：通信链路真实调用

```
3× BL xQueueGenericCreate       ← 3 个队列
1× BL xQueueCreateMutex         ← printf 互斥量
3× BL xQueueGenericReceive      ← Beep/Key/Uart 阻塞收
2× BL xQueueGenericSendFromISR  ← 两个按键 ISR
9× BL Delay_us                  ← DHT11 us 时序
2× BL vTaskDelay                ← LED / DHT11 周期延时
```

### ⚠ 编译踩坑实录

**坑 1**：首次编译报 `L6218E: Undefined symbol xQueueCreateMutex`——`FreeRTOSConfig.h` 里 `configUSE_MUTEXES=0`，`xSemaphoreCreateMutex` 退化调用未编译的函数。改成 1 后 0 Error。

**坑 2**：UV4 `-o` 日志不落在指定路径，权威日志在 `Output/Task09_FreeRTOSMulti.build_log.htm`。编译后按时间戳找最新日志，别读旧的。

---

## 9. 踩坑表

| 坑 | 现象 | 处理 |
|---|---|---|
| 照抄 template-freertos移植 的 config | 任务切换卡死（PendSV 是 `B .`） | 用 template-freeRTOS点亮LED 的 config，含 SVC/PendSV 映射宏 |
| `configUSE_MUTEXES=0` | 链接报 `xQueueCreateMutex` 未定义 | 改成 1 |
| ISR 优先级沿用抢占 1 | 潜藏 HardFault（违反 FromISR 约束） | PriorityGroup_4 + 抢占 6（≥5） |
| 任务里用 `Delay_ms` 空转 | 拖累所有任务，调度失效 | 换 `vTaskDelay`；us 时序用 DWT |
| 再调 `SysTick_Init()` | 破坏 RTOS 1ms tick，`vTaskDelay` 失准 | 删掉，SysTick 交给调度器 |
| 任务函数 `return` | HardFault / 未定义行为 | `while(1)` 不返回，退出用 `vTaskDelete(NULL)` |
| ISR 里 `printf` | ISR 变长 + mutex 死锁 | ISR 只 `USART1_SendByte` 回显 |
| 多任务同时 printf | 字符交错串味 | mutex 包住整条 printf |
| 堆不够 | `vTaskStartScheduler()` 返回 | 查 `xPortGetFreeHeapSize()`，减栈或增堆 |

---

## 10. 复用映射表

| 本任务知识点 | 复用来源 | 卡片/讲义 |
|---|---|---|
| 标准库工程结构、5 个库挂载 | 任务 1~8 | `kp-stm32-stdlib-project` |
| LED 8 色 / 蜂鸣器 / EXTI 按键 / USART+printf | 任务 2~6 | 本工程对应模块（零改动） |
| DHT11 单总线时序 + 校验和 | 任务 8 | `kp-stm32-dht11`，本工程 `bsp_dht11.c` |
| FreeRTOS 移植三层 + SysTick 交接 | **本章新增** | `kp-stm32-freertos-port`，课程 CH06 第四、五节 |
| DWT us 延时 | **本章新增** | 本地 `template/User/dwt_delay/core_delay.c` |
| 队列 + 互斥量 + FromISR | **本章新增** | 课程 CH06 第五节 |
| 中断优先级约束 | **本章新增** | `kp-stm32-task-priority`，课程 CH06 §4.2 |
| 栈与堆内存账 | **本章新增** | `kp-stm32-task-stack`、`kp-stm32-stack-highwater` |

---

## 11. 课堂节奏建议

| 时间 | 内容 |
|---|---|
| 30 min | 裸机困境 vs RTOS 方案；任务四状态；`vTaskDelay` vs `Delay_ms` 对比实验 |
| 40 min | 三层源码移植；FreeRTOSConfig 关键宏；**SVC/PendSV 向量映射坑**；SysTick 交接 |
| 45 min | 5 任务创建；队列+互斥量通信；FromISR + 中断优先级约束；DWT us 时序 |
| 35 min | 编译、库变化对比（ST库零新增 + FreeRTOS 源码分组）、串口实测四件事并行 |

### 验收标准

1. 编译 **0 Error / 0 Warning**，hex 时间戳晚于源码，日志是本次构建。
2. 串口复位看到 `==== Task09 FreeRTOS multitask ====` 和 `All 5 tasks created.`
3. LED 8 色 500ms 循环**同时**每 2 秒打印温湿度；打字立刻回显——四件事并行不卡顿。
4. KEY1 切 LED 显示、KEY2 切蜂鸣器，响应迅速（队列唤醒高优先级任务）。
5. 学生能回答：为什么 ISR 优先级要 ≥5？为什么 SVC/PendSV 要有映射宏？为什么 DHT11 用 DWT 不用 vTaskDelay？
6. 能说清库变化：**ST 标准库零新增**，新增的是 FreeRTOS 源码分组（6+2 个 `.c`）和自写任务模块。
7. 能解释栈单位是字（256 字 = 1024 字节）、FreeRTOS 优先级数值大者高。

---

> **板书收尾**：
> **RTOS = 调度器接管 CPU：任务独立栈、优先级抢占、vTaskDelay 不占 CPU。**
> **SysTick 交接：裸机延时退场 → 调度 tick 1ms；us 时序靠 DWT->CYCCNT。**
> **队列解耦 ISR 与任务，mutex 保护 printf，FromISR 要求中断优先级 ≥5。**
> **库变化：ST 库零新增；FreeRTOS 源码 6+2 是第三方内核，USER 的 5 任务是我们写的。**
