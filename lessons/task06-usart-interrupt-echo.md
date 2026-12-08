# 任务 6 · USART 串口中断回显：换一个中断源，再验证一遍中断机制

> 课时：2 课时（90 min）
> 工程：`projects/task06-usart-echo/`
> hex：`projects/task06-usart-echo/Output/Task06_UsartEcho.hex`
> 前置：任务 5（EXTI 外部中断按键）
> 复用卡片：`kp-stm32-usart-redirect`（USART 与 printf 重定向）、`kp-stm32-exti-nvic`（中断六步链路）

---

## 0. 本章定位：为什么要"再做一遍中断"

任务 5 我们已经建立了中断的完整心智模型——**六步链路 + ISR 三原则**。但那时触发源只有一个：按键电平变化。学生很容易把"中断"和"EXTI 按键"绑死，以为中断就是按键的专属写法。

本章换一个**片上外设**当中断源：**USART1 收到一个字节**。让学生亲手确认——

> 板书第一句：**中断链路与中断源无关。换了外设，六步照走，三原则照守。**

串口还顺手解决了一个工程问题：从此有了 **printf 调试通道**，后面调 DHT11、ESP8266 时不用再靠 LED 闪码猜数据。

---

## 1. 任务目标与验收现象

| 项 | 内容 |
|---|---|
| 硬件通道 | USART1：PA9(TX)、PA10(RX)，板载 CH340 转 USB 接电脑 |
| 串口参数 | 115200 / 8 数据位 / 1 停止位 / 无校验 / 无流控（8-N-1） |
| 中断源 | **RXNE**（接收数据寄存器非空）：收到一个字节就进中断 |
| 中断现象 | 电脑串口助手发一个字符 → MCU **原样回显**同一个字符 |
| 附加功能 | printf 开机打印三行提示（走的也是 USART1） |
| 保留对照 | 任务 5 的 KEY1/KEY2 中断按键照常工作（LED 混色开关 / 蜂鸣器响停） |
| 定时机制 | **不变**——任务 2 空循环延时，500ms 拆 5×100ms 插检查点，无定时器 |

### 课堂验收操作

1. 烧录 hex，串口助手选对 COM 口、设 115200 8-N-1，打开串口。
2. 复位 MCU → 看到三行开机提示：`==== Task06 USART1 RXNE interrupt echo ====` 等。
3. 发送字符 `A` → 收到 `A`；连续发 `STM32` → 原样收到 `STM32`。
4. 按 KEY1 → LED 混色熄灭/恢复；按 KEY2 → 蜂鸣器响/停。**验证两类中断共存互不干扰。**
5. 回答：串口中断和按键中断的清标志方式有什么不同？（见 §3.3）

---

## 2. 中断机制复现：把任务 5 的六步链路套到串口上

### 2.1 六步链路对照（★ 本章核心表）

| 步骤 | 任务 5：EXTI 按键 | 任务 6：USART1 接收 |
|---|---|---|
| ① 事件发生 | PA0 电平从低变高（按键按下） | PA10 收到一个字节，RXNE 标志置 1 |
| ② 外设挂起标志 | EXTI 挂起寄存器 PR 置 1 | USART_SR 的 RXNE 置 1 |
| ③ NVIC 裁决 | `EXTI0_IRQn`，抢占 1/子 1 | `USART1_IRQn`，抢占 1/子 1 |
| ④ 压栈 + 查向量表 | `[WEAK]` 默认实现 → `EXTI0_IRQHandler` | 同机制 → `USART1_IRQHandler` |
| ⑤ ISR 做两件事 | 置 `s_key1_pressed` + 调 `EXTI_ClearITPendingBit()` | 读 DR 存字节 + 置 `s_rx_done`（**读 DR 自动清 RXNE**） |
| ⑥ 出栈返回，主循环处理 | 检查点切 LED | 检查点 `printf("%c")` 回显 |

**结论**：除了①④⑤的具体动作，整条链路一模一样。中断不是按键专属，是 CM3 内核的一套通用机制。

### 2.2 两级中断开关（本任务再强调）

| 级别 | 任务 5 | 任务 6 |
|---|---|---|
| 外设级 | `EXTI_Init(LineCmd = ENABLE)` | `USART_ITConfig(USART1, USART_IT_RXNE, ENABLE)` |
| 内核级 | `NVIC_Init(EXTI0_IRQn)` | `NVIC_Init(USART1_IRQn)` |

**少开任何一级，中断都不进。** 这是学生调试中断时第一件要查的事。

### 2.3 ISR 三原则复现

```c
void USART1_IRQHandler(void)
{
    if (USART_GetITStatus(DEBUG_USARTx, USART_IT_RXNE) != RESET)
    {
        s_rx_byte = (uint8_t)USART_ReceiveData(DEBUG_USARTx);  /* 读 DR，自动清 RXNE */
        s_rx_done = 1;                                        /* 只置标志 */
    }
}
```

| 原则 | 本任务如何体现 |
|---|---|
| **短** | ISR 里没有 `printf`、没有 `Delay`——反汇编实测只有 12 条指令 |
| **清标志** | 读 `USART_ReceiveData()` 即读 DR，硬件自动清 RXNE（与 EXTI 不同，见 §3.3） |
| **volatile** | `s_rx_byte` / `s_rx_done` 都声明 `static volatile uint8_t` |

**回显为什么放主循环？** 因为回显要调 `printf()`（阻塞等 TXE），放进 ISR 就等于把 ISR 拖成"等发送完成"，任务 5 讲过的"中断里死等，连更高优先级中断都进不来"就会重演。ISR 只打 flag，脏活留主循环。

---

## 3. USART1 串口配置详解

### 3.1 硬件映射与时钟（与 EXTI 的关键差异）

| 项 | 任务 5 EXTI | 任务 6 USART1 |
|---|---|---|
| 引脚 | PA0 / PC13（GPIO 输入） | **PA9 = TX（复用推挽）**、**PA10 = RX（浮空输入）** |
| 时钟总线 | APB2 GPIO + **AFIO**（必须开） | APB2 GPIOA + USART1，**不需要 AFIO** |
| 为什么 | EXTI 线要经过 AFIO 的 EXTICR 映射端口 | USART1 默认就在 PA9/PA10，不重映射就不动 AFIO |

> 易错点：学生容易照抄任务 5 把 `RCC_APB2Periph_AFIO` 也打开——开了不报错，但会误以为 AFIO 是中断必需。借此讲清 AFIO 只服务于"引脚重映射/EXTI 映射"。

### 3.2 配置链路六步

| 步骤 | 代码 | 漏了会怎样 |
|---|---|---|
| ① 开时钟 | `RCC_APB2PeriphClockCmd(GPIOA \| USART1, ENABLE)` | 外设无时钟，全无效 |
| ② TX 引脚 | `GPIO_Mode_AF_PP`（复用推挽，50MHz） | 引脚不归 USART 控制，发不出 |
| ② RX 引脚 | `GPIO_Mode_IN_FLOATING`（浮空输入） | 收不到电平 |
| ③ 串口参数 | `USART_Init()` 设 115200/8N1/收发 | 波特率不匹配 → 乱码 |
| ④ 外设中断开关 | `USART_ITConfig(USART1, USART_IT_RXNE, ENABLE)` | RXNE 置位也不发中断请求 |
| ⑤ 内核中断开关 | `NVIC_Init(USART1_IRQn)` | NVIC 不响应 |
| ⑥ 使能外设 | `USART_Cmd(USART1, ENABLE)` | 串口不工作 |

### 3.3 ★ 清标志方式对比（课堂必考）

| | EXTI（任务 5） | USART RXNE（任务 6） |
|---|---|---|
| 标志位置 | EXTI 挂起寄存器 PR | USART_SR 的 RXNE 位 |
| 清除方式 | **显式调用** `EXTI_ClearITPendingBit(line)` | **读数据寄存器 DR**（`USART_ReceiveData()` 内部就是读 DR） |
| 不清的后果 | 退出 ISR 立刻重进，死循环 | RXNE 一直为 1，同样不断重进中断 |
| 记住一句 | EXTI 要"手动清" | RXNE 要"读出来就清" |

> 这也是为什么 ISR 里那句 `USART_ReceiveData()` 不能省——它既拿到数据，又顺便清了中断标志，一箭双雕。

### 3.4 printf 重定向（`fputc`）

```c
int fputc(int ch, FILE *f)
{
    (void)f;
    USART1_SendByte((uint8_t)ch);   /* 阻塞等 TXE */
    return ch;
}
```

- Keil 工程已勾 **Use MicroLIB**（`.uvprojx` 里 `useUlib=1`），标准库的 `printf` 底层会调到我们重写的 `fputc`。
- `USART1_SendByte()` 内部等 `USART_FLAG_TXE`（发送数据寄存器空），所以 `printf` 是**阻塞**的。
- **不要**在 ISR 里调 `printf`——三原则第一条。

---

## 4. 新库与配置结构体详解

### 4.1 ★ 本任务新增标准库：`stm32f10x_usart.c`

**这是项目开始以来第二次真正新增库文件**（第一次是任务 5 的 `stm32f10x_exti.c`）。

| 库文件 | 作用 | 本任务用到的函数 |
|---|---|---|
| `stm32f10x_usart.c` | 管理 USART 初始化、数据收发、中断使能与标志查询 | `USART_Init()`、`USART_Cmd()`、`USART_ITConfig()`、`USART_GetITStatus()`、`USART_ReceiveData()`、`USART_SendData()`、`USART_GetFlagStatus()` |

**没有新增但关键的库函数**：`NVIC_Init()` 属已挂 `misc.c`；`GPIO_Init()`/`GPIO_AF` 配置属已挂 `stm32f10x_gpio.c`；`RCC_APB2PeriphClockCmd()` 属已挂 `stm32f10x_rcc.c`。

> 一句话：**新增库只有 1 个 `stm32f10x_usart.c`，其余全复用已挂的库。**

### 4.2 `USART_InitTypeDef` 逐字段

```c
USART_InitStructure.USART_BaudRate            = 115200;
USART_InitStructure.USART_WordLength          = USART_WordLength_8b;      /* 8 数据位 */
USART_InitStructure.USART_StopBits            = USART_StopBits_1;         /* 1 停止位 */
USART_InitStructure.USART_Parity              = USART_Parity_No;          /* 无校验 */
USART_InitStructure.USART_HardwareFlowControl = USART_HardwareFlowControl_None;
USART_InitStructure.USART_Mode                = USART_Mode_Rx | USART_Mode_Tx;
USART_Init(USART1, &USART_InitStructure);
```

**波特率要两端一致**：MCU 设 115200，串口助手也必须 115200，否则收到乱码。

---

## 5. 库变化对比（★ 每个新项目必做）

对比基准：任务 5（`projects/task05-exti-key/`）

| 对比项 | 任务 5 | 任务 6 | 变化 |
|---|---|---|---|
| FWLB 分组 | misc.c / gpio.c / rcc.c / **exti.c** | + **stm32f10x_usart.c** | **★ 新增 1 个库（第二次真新增）** |
| CMSIS 分组 | core_cm3.c / stm32f10x.c / system_stm32f10x.c | 完全相同 | 零新增 |
| `Libraries/FWlib/src/` | 23 个 `.c` | 23 个 `.c`（usart.c 一直在磁盘上，只是之前没挂） | 磁盘数量不变 |
| USER 分组 | main.c / led / delay / exti / beep | main.c / led / delay / exti / beep / **bsp_usart.c** | 新增 1 个自写模块 |
| IncludePath | `..\..\User\usart`（模板预留，空目录） | 同左，填入真实模块 | 路径字符串**不变**——模板预留第一次真正用上 |

### 新增库文件的作用（逐个点名）

**`stm32f10x_usart.c`**（ST 官方标准库，路径 `Libraries/FWlib/src/stm32f10x_usart.c`）

| 函数 | 作用 | 本任务调用位置 |
|---|---|---|
| `USART_Init()` | 配置波特率/字长/停止位/校验/收发模式 | `bsp_usart.c` 的 `USART1_Config()` |
| `USART_Cmd()` | 使能 USART1 外设 | 同上 |
| `USART_ITConfig()` | 打开 RXNE 接收中断（外设级开关） | 同上 |
| `USART_GetITStatus()` | ISR 里判断是不是 RXNE 触发 | `main.c` 的 `USART1_IRQHandler()` |
| `USART_ReceiveData()` | 读 DR 拿字节，**同时自动清 RXNE** | 同上 |
| `USART_SendData()` / `USART_GetFlagStatus()` | 发送单字节 / 查 TXE | `bsp_usart.c` 的 `USART1_SendByte()` |

> **库文件 vs 自写模块**：USER 分组多出的 `bsp_usart.c` 是**我们写的模块**，不算库变化；FWLB 分组的 `stm32f10x_usart.c` 才是**真正的库新增**。编译日志 `compiling stm32f10x_usart.c...` 就是实证。

---

## 6. 编译验证与机器码证据

```
Build target 'Task06_UsartEcho'
compiling stm32f10x_usart.c...          ← 新库确实被编译
compiling bsp_usart.c...                ← 新自写模块确实被编译
"...\Output\Task06_UsartEcho.axf" - 0 Error(s), 0 Warning(s).
```

hex：`Output/Task06_UsartEcho.hex`（10663 字节，18:15:03 生成，`CreateHexFile=1`）
对比任务 5 的 6703 字节——多出的约 4KB 就是新链进来的串口库代码。

### 反汇编实证

**① ISR 依然短小**——`USART1_IRQHandler` 全程 12 条指令：

```asm
0x080009b0  PUSH   {r4,lr}
0x080009b2  MOV    r1,#0x525              ; USART_IT_RXNE
0x080009b6  LDR    r0,=0x40013800         ; USART1 基址
0x080009b8  BL     USART_GetITStatus
0x080009bc  CBZ    r0,0x80009ce           ; 不是 RXNE 就退出
0x080009be  LDR    r0,=0x40013800
0x080009c0  BL     USART_ReceiveData      ; ★ 读 DR = 取数据 + 清 RXNE
0x080009c4  LDR    r1,=0x20000014         ; s_rx_byte
0x080009c6  STRB   r0,[r1,#0]             ; ★ 存字节
0x080009c8  MOVS   r0,#1
0x080009ca  LDR    r1,=0x20000015         ; s_rx_done
0x080009cc  STRB   r0,[r1,#0]             ; ★ 只置标志
0x080009ce  POP    {r4,pc}
```

**② 共享标志在 SRAM**：`s_rx_byte @ 0x20000014`、`s_rx_done @ 0x20000015`，两个字节，volatile 保证主循环每次从内存读。

**③ 符号表确认链入**：`USART1_IRQHandler @ 0x080009b0`、`USART1_Config @ 0x08000924`、`fputc @ 0x08000cf4`、`USART_ReceiveData @ 0x08000bcc`——全部在最终 axf/hex 里。

---

## 7. 踩坑表

| 坑 | 现象 | 处理 |
|---|---|---|
| 串口助手波特率不是 115200 | 回显乱码 | 两端都设 115200 8-N-1 |
| 跳线帽没接 PA9/PA10 到 CH340 | 电脑收不到开机提示 | 检查指南者板载跳线 |
| ISR 里没读 DR（只判断不收） | RXNE 不清，无限重进中断 | 必须调 `USART_ReceiveData()` |
| 照抄任务 5 开了 AFIO 还觉得是必需 | 不报错但概念混淆 | USART1 默认引脚无需 AFIO，讲清差异 |
| 忘开 `USART_ITConfig(RXNE)` | 串口能发不能收中断 | 外设级 + NVIC 两级开关都要开 |
| ISR 里直接 printf | ISR 变长，按键中断被拖慢 | 回显放主循环，ISR 只置标志 |
| 标志没加 volatile | Debug 正常、Release 失灵 | `static volatile uint8_t` |
| ISR 函数名写错 | 进默认空函数，无反应 | 必须与向量表 `USART1_IRQHandler` 完全一致 |
| 下载了旧 hex | 现象毫无变化 | 核对 hex 时间戳晚于最后一次编译；本工程 hex 名是 `Task06_UsartEcho.hex`，不是 `Task05_ExtiKey.hex` |
| 复制工程时把旧 `build.log` / 旧嵌套工程带过来 | 误读旧日志以为没编译新库 | 编译后看清 UV4 真正写的日志位置；旧 hex 一定要删干净 |

---

## 8. 复用映射表

| 本任务知识点 | 复用来源 | 卡片/讲义 |
|---|---|---|
| 标准库工程结构、库的挂载 | 任务 1 | `kp-stm32-stdlib-project` |
| 空循环延时模块 | 任务 2 `delay/` | 本工程代码（零改动） |
| 8 色函数指针表 | 任务 3 `led/` | 本工程代码（零改动） |
| 蜂鸣器 PA8 高电平响 | 任务 2 `beep/` | 本工程代码（零改动） |
| GPIO 输入配置、有效电平 | 任务 4 | 本工程对比 |
| EXTI → NVIC → ISR 六步链路、ISR 三原则 | 任务 5（**本章迁移验证**） | `kp-stm32-exti-nvic` |
| 500ms 拆 5×100ms 检查点 | 任务 5 | 本工程 main.c |
| USART1 配置、printf 重定向 | **本章新增** | `kp-stm32-usart-redirect` |
| RXNE 中断清标志（读 DR） | **本章新增** | 本工程 main.c |

---

## 9. 课堂节奏建议

| 时间 | 内容 |
|---|---|
| 10 min | 提出"中断是不是按键专属"，引出串口中断复现；板书六步链路对照表 |
| 15 min | USART1 硬件映射、APB2 时钟、无需 AFIO 的原因；USART 配置六步 |
| 15 min | 写 `usart/` 模块 + `fputc` 重定向；讲两级中断开关 |
| 10 min | 写 `USART1_IRQHandler`，对照任务 5 讲 ISR 三原则与"读 DR 清标志" |
| 10 min | 编译、库变化对比、串口助手实测回显 + 按键对照、反汇编看 ISR |

### 验收标准

1. 编译 **0 Error / 0 Warning**；hex 时间戳晚于最后一次编译。
2. 串口助手能收到开机提示；发字符能原样回显；按键中断照常工作。
3. 学生能口述六步链路在串口场景下的每一步，说清"换了中断源，机制不变"。
4. 能回答：RXNE 和 EXTI 清标志方式有什么不同？为什么回显不放 ISR？为什么 printf 重定向后 ISR 里更不能 printf？
5. 能指出本任务相对任务 5 **新增了哪个库文件**、作用是什么；能区分库新增与自写模块新增。

---

> **板书收尾**：
> **中断链路与中断源无关：按键能触发，串口收字节也能触发。**
> **六步链路不变，ISR 三原则不变：短、清标志、volatile。**
> **清标志方式不同：EXTI 手动 ClearITPendingBit，USART 读 DR 自动清。**
> **库变化：新增 stm32f10x_usart.c（USART 初始化/收发/RXNE 中断）；自写模块 bsp_usart.c 不算库。**
> **printf 重定向 = fputc 走 USART1；阻塞发送，绝不放 ISR。**
