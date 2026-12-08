# 任务 4 · GPIO 输入：按键轮询控制 LED 与蜂鸣器

> 课时：2 课时（90 min）
> 工程：`projects/task04-key-polling/`
> hex：`projects/task04-key-polling/Output/Task04_KeyPolling.hex`
> 前置：任务 1（框架与库）、任务 2（蜂鸣器 + delay 模块）、任务 3（LED 混色）

---

## 0. 本章定位（先讲给学生的三句话）

1. **前三个任务都是 GPIO 输出**——我们一直在"写"引脚（点亮 LED、驱动蜂鸣器）。本章第一次做 **GPIO 输入**：读引脚电平，感知外部世界。
2. **本章故意不用中断**，用最朴素的"轮询"读按键。目的不是教一个"能用"的方案，而是让学生**亲手量出轮询的慢**——下一章加 EXTI 中断时，对比才会刻骨铭心。
3. 代码依然分模块：`key/`（新）、`led/`、`beep/`、`delay/`（全部复用）。`main.c` 只做编排。

---

## 1. 任务目标与验收现象

| 项 | 内容 |
|---|---|
| KEY1（PA0） | 按一次：LED 混色显示 **切灭**；再按一次：**恢复**混色循环 |
| KEY2（PC13） | 按一次：蜂鸣器 **响**；再按一次：**停** |
| 背景任务 | LED 8 色混色循环（红绿蓝黄紫青白灭，每色约 500ms）一直跑 |
| 控制方式 | **轮询**：主循环主动读 IDR 寄存器；无 EXTI、无 NVIC、无定时器 |
| 预期体验 | **按键明显迟钝**——按下后最长要等约 0.5 秒才有反应；按住键时整个系统卡死 |

> **这就是本任务要的"现象"**：学生如果觉得"怎么按了没反应"，教学目的就达到了。别急着修，先让他量。

---

## 2. GPIO 输入原理（★ 本章重点）

### 2.1 输出 vs 输入：方向变了，思考方式也要变

| | GPIO 输出（任务 2/3） | GPIO 输入（本章） |
|---|---|---|
| 库函数 | `GPIO_SetBits()` / `GPIO_ResetBits()` | `GPIO_ReadInputDataBit()` |
| 操作的寄存器 | **ODR / BSRR / BRR**（写） | **IDR**（读） |
| 初始化结构体 | `GPIO_Mode = GPIO_Mode_Out_PP` | `GPIO_Mode = GPIO_Mode_IN_FLOATING` |
| 关心什么 | 输出什么电平、驱动能力 | 外部给什么电平、有效电平是高还是低 |

关键认知：**输入模式下，电平由外部电路决定，MCU 只是"读"。** 所以必须先搞清楚硬件怎么接，才能决定用哪种输入模式、哪种电平算"按下"。

### 2.2 指南者按键硬件事实（实测）

| 按键 | 引脚 | 未按下 | 按下 | 有效电平 |
|---|---|---|---|---|
| KEY1 | **PA0** | 低（下拉电阻） | 高（接 3.3V） | **KEY_ON = 1** |
| KEY2 | **PC13** | 低（下拉电阻） | 高（接 3.3V） | **KEY_ON = 1** |

> 官方驱动里写着：
> ```c
> #define KEY_ON  1
> #define KEY_OFF 0
> ```
> 换个板子如果按键是"按下接地"，就要改成 `KEY_ON 0 / KEY_OFF 1`，代码其余部分不动——**把硬件差异收敛到一个宏**，这是好习惯。

### 2.3 四种输入模式怎么选（考试常考）

| 模式 | 宏 | 适用场景 |
|---|---|---|
| 浮空输入 | `GPIO_Mode_IN_FLOATING` | **外部已有上拉/下拉电阻**，电平稳定。指南者按键就是这种 ✓ |
| 上拉输入 | `GPIO_Mode_IPU` | 外部没有上拉，按键按下接地（低有效）时用 |
| 下拉输入 | `GPIO_Mode_IPD` | 外部没有下拉，按键按下接 3.3V（高有效）时用 |
| 模拟输入 | `GPIO_Mode_AIN` | ADC 采集，不在本章范围 |

**为什么指南者用浮空？** 因为板子上已经有下拉电阻，未按下时电平稳定为低。如果再开内部上拉，反而和外部下拉打架。一句话：**外部有电阻 → 浮空；外部没电阻 → 用内部上/下拉。**

### 2.4 读取的核心库函数

```c
uint8_t Key_Scan(GPIO_TypeDef* GPIOx, uint16_t GPIO_Pin)
{
    if (GPIO_ReadInputDataBit(GPIOx, GPIO_Pin) == KEY_ON)   /* 读 IDR 某一位 */
    {
        while (GPIO_ReadInputDataBit(GPIOx, GPIO_Pin) == KEY_ON);  /* 死等释放 */
        return KEY_ON;
    }
    else
        return KEY_OFF;
}
```

`GPIO_ReadInputDataBit()` 剥到最后就是读 `GPIOx->IDR & (1<<pin)`——和任务 1 讲的 `GPIO_SetBits()` 写 `BSRR` 是对称操作。让学生在 Keil 里跟进去看一眼实现，呼应任务 1 的"库的使用"。

---

## 3. 分模块代码讲解

### 3.1 `User/key/bsp_key.h` —— 把硬件差异收敛成宏

```c
#define KEY1_GPIO_CLK   RCC_APB2Periph_GPIOA
#define KEY1_GPIO_PORT  GPIOA
#define KEY1_GPIO_PIN   GPIO_Pin_0

#define KEY2_GPIO_CLK   RCC_APB2Periph_GPIOC
#define KEY2_GPIO_PORT  GPIOC
#define KEY2_GPIO_PIN   GPIO_Pin_13

#define KEY_ON          1     /* 按下 = 高电平 */
#define KEY_OFF         0
```

换按键、换板子只改这几个宏，`main.c` 一个字不用动。这就是任务 1 讲的"模块化"在实际项目里的价值。

### 3.2 `User/key/bsp_key.c` —— 配置 + 扫描

配置部分（`Key_GPIO_Config()`）：
1. `RCC_APB2PeriphClockCmd(KEY1_GPIO_CLK | KEY2_GPIO_CLK, ENABLE)` —— 输入端也要开时钟（新手常忘）
2. PA0 / PC13 都设 `GPIO_Mode_IN_FLOATING`
3. `GPIO_Init()` 写入 CRH/CRL

扫描部分就是 2.4 的代码。**那个 `while` 死等释放是本任务故意保留的"慢点 2"**，讲的时候要停下来让学生看清楚：CPU 在这里原地打转，什么别的都干不了。

### 3.3 `User/main.c` —— 编排与两个"慢"

```c
Key_GPIO_Config();      /* 本章主角：输入配置 */
LED_GPIO_Config();
BEEP_GPIO_Config();

while (1)
{
    for (i = 0; i < COLOR_COUNT; i++)
    {
        if (led_show) color_cycle[i]();
        else          LED_ALL_OFF();

        Delay(DELAY_COLOR);        /* ★ 慢点1：500ms 空循环阻塞 */

        if (Key_Scan(KEY1_GPIO_PORT, KEY1_GPIO_PIN) == KEY_ON)  /* ★ 慢点2 */
            led_show = !led_show;

        if (Key_Scan(KEY2_GPIO_PORT, KEY2_GPIO_PIN) == KEY_ON)
        {
            beep_on = !beep_on;
            if (beep_on) BEEP_On(); else BEEP_Off();
        }
    }
}
```

**分层**：应用层不碰寄存器、不直接读 IDR，只调 `Key_Scan()` / `BEEP_On()` / `color_cycle[]`——前三个任务的模块在这里全部会师。

### 3.4 复用的三个模块（原封不动）

| 模块 | 来源 | 本任务改动 |
|---|---|---|
| `delay/` | 任务 2 建立，任务 3 复用 | **零改动**（`DELAY_COLOR` 任务 3 已加） |
| `led/` | 任务 3 | **零改动**（8 色函数表直接拿来用） |
| `beep/` | 任务 2 | **零改动**（任务 3 删了，本任务从任务 2 拿回来） |

> 讲这里的时候停一下：三个模块跨三个任务没改一行代码，这就是模块化的回报。

---

## 4. 轮询为什么慢（★ 本任务的核心体验）

### 4.1 慢点 1：长延时把按键扫描"挤"到后面

主循环先点颜色，再 `Delay(500ms)`，**然后**才轮到按键扫描。按键是随机时刻发生的，但 CPU 只有在 500ms 走完后才会去看一眼。

- 最好情况：按键刚好在扫描前一刻按下 → 几乎立即响应
- 最坏情况：按键刚扫完就按下 → 要等整整 500ms

**课堂实测方法**：让学生用手机秒表，从按下 KEY2 到听到蜂鸣器响，重复 5 次，记录最长/最短。会明显感到"有时快有时慢"，这就是轮询的**响应延迟不确定**。

### 4.2 慢点 2：死等释放把 CPU 锁死

`Key_Scan()` 里的 `while(GPIO_ReadInputDataBit()==KEY_ON);` 会一直读到按键松开。

**课堂实验**：按住 KEY2 不放超过 2 秒，观察：
- LED 停止换色（卡在某一色）
- 再按 KEY1 完全没反应（根本扫不到）
- 松开 KEY2 后一切恢复

这说明轮询是**串行**的：一件事占住 CPU，其他事全部排队。

### 4.3 为下一章埋的钩子（板书一定要写）

| 现象 | 根因 | 下一章怎么解决 |
|---|---|---|
| 按键最长等 500ms | CPU 在空循环延时里，没去看按键 | EXTI 中断：按键瞬间打断 CPU，立刻响应 |
| 按住键系统全停 | `Key_Scan` 死等释放，CPU 被独占 | 中断里只置标志位，主循环快进快出，不死等 |
| 两键同时按会漏 | 串行扫描，扫 A 时 B 的事件过去了 | 两个中断源各自独立触发，互不阻塞 |

> 一句话收尾：**不是代码写得不好，是"轮询"这个机制本身就有天花板。** 下一章用中断，不是换个写法，是换一种思维方式。

---

## 5. 库变化对比（每个新项目必做）

对比基准：任务 3（`projects/task03-rgb-led/`）

| 对比项 | 任务 3 | 任务 4 | 变化 |
|---|---|---|---|
| FWLB 分组 | misc.c / stm32f10x_gpio.c / stm32f10x_rcc.c | 完全相同 | **零新增** |
| CMSIS 分组 | core_cm3.c / stm32f10x.c / system_stm32f10x.c | 完全相同 | 零新增 |
| `Libraries/FWlib/src/` | 23 个 `.c` | 23 个 `.c` | 零新增 |
| USER 分组 | main.c / bsp_led.c / bsp_delay.c | + bsp_key.c、bsp_beep.c | 2 个**自写模块** |
| IncludePath | `User\led` … `User\Key`（大写） | `User\led` … `User\key`（小写） | 仅大小写规范统一 |

**结论：标准库零新增。**

原因：`GPIO_ReadInputDataBit()` 属于 `stm32f10x_gpio.c`，`RCC_APB2PeriphClockCmd()` 属于 `stm32f10x_rcc.c`——**这两个库文件任务 1 就挂好了**。GPIO 输入和输出用的是同一个库文件，只是调的函数不同。

> **别混淆**：USER 分组多了 `bsp_key.c` 和 `bsp_beep.c`，这是**我们自己写的驱动模块**，不是 ST 官方库文件。"多了 `.c` 文件" ≠ "库增加"。
>
> 预告：真正需要挂新库是后面的 I2C（MPU6050/DHT11 用 `stm32f10x_i2c.c`）、USART（ESP8266 用 `stm32f10x_usart.c`）、TIM（PWM 用 `stm32f10x_tim.c`）时。

---

## 6. 编译验证与机器码证据

```
Build target 'Task04_KeyPolling'
"..\..\Output\Task04_KeyPolling.axf" - 0 Error(s), 0 Warning(s).
```

hex：`Output/Task04_KeyPolling.hex`（5173 字节，17:30 生成，Create HEX File 已勾）

### 反汇编实证（用 `fromelf -c` 实测）

**慢点 2 的死等循环**——`Key_Scan` 里真的有个原地打转的 `BEQ`：

```asm
0x0800037a  BL   GPIO_ReadInputDataBit      ; 读 IDR
0x0800037e  CMP  r0,#1
0x08000380  BNE  0x8000394                  ; 没按下 → 返回 0
0x08000384  BL   GPIO_ReadInputDataBit      ; ★ 循环起点
0x0800038c  CMP  r0,#1
0x0800038e  BEQ  0x8000384                  ; ★ 还是按下 → 跳回去继续读（死等）
0x08000390  MOVS r0,#1
```

**慢点 1 的先后顺序**——main 里必须先延时、后扫键：

```asm
BLX  r0                    ; 点亮当前颜色
MOV  r0,#0x3c0000          ; 500ms 参数
BL   Delay                 ; ★ 空循环阻塞
MOV  r1,#1
LDR  r0,=0x40010800        ; GPIOA
BL   Key_Scan              ; ★ 延时结束后才扫 KEY1
MOV  r1,#0x2000            ; GPIO_Pin_13，准备扫 KEY2
```

两段机器码把"轮询慢"从概念变成了可指认的指令。

---

## 7. 踩坑表

| 坑 | 现象 | 处理 |
|---|---|---|
| 忘开 GPIO 时钟 | 按键永远读不到高电平 | `RCC_APB2PeriphClockCmd()` 把 KEY1/KEY2 端口都打开 |
| 输入模式选错 | 电平乱跳、按键失灵 | 外部有下拉电阻 → `GPIO_Mode_IN_FLOATING`；不要私自开内部上拉 |
| 有效电平搞反 | 不按反而触发 | 看硬件：指南者按下是高电平 → `KEY_ON 1` |
| IncludePath 大小写 | `cannot open bsp_key.h` | 建 `User/key/` 就把 IncludePath 里的 `User\Key` 改成小写 |
| 下载了旧 hex | 烧录后毫无变化 | 核对 hex 时间戳晚于最后一次编译（任务 2 踩过） |
| **按住键以为死机** | LED 停、另一键失灵 | **不是 bug**，是 `Key_Scan` 死等释放，本任务故意保留 |

---

## 8. 复用映射表

| 本任务知识点 | 复用来源 | 卡片/讲义 |
|---|---|---|
| 标准库工程结构、库的使用 | 任务 1 | `kp-stm32-stdlib-project` |
| GPIO 输出、低电平点亮 | 任务 3 | `kp-stm32-gpio-pushpull` |
| 空循环延时模块 | 任务 2 `delay/` | 本工程代码 |
| 8 色函数指针表 | 任务 3 `led/` | 本工程代码 |
| 蜂鸣器 PA8 高电平响 | 任务 2 `beep/` | `kp-stm32-buzzer-led`（蜂鸣器那条描述有误，以代码为准） |
| GPIO 输入模式 / IDR | 本章新增 | 讲解以官方 `13-GPIO输入—按键检测` 例程为准 |

---

## 9. 课堂节奏建议

| 时间 | 内容 |
|---|---|
| 15 min | 输出 vs 输入对比；四种输入模式；指南者按键硬件（高有效） |
| 15 min | 写 `key/` 模块：开时钟 → 浮空输入 → `Key_Scan()`；跟进 `GPIO_ReadInputDataBit()` 看 IDR |
| 10 min | `main.c` 编排：三模块初始化 → 背景混色 → 两键扫描 |
| 15 min | **实测慢**：秒表量响应延迟；按住键看系统停摆；板书三个"轮询硬伤" |
| 10 min | 编译、库变化对比、下载验现象 |

### 验收标准

1. 编译 **0 Error / 0 Warning**；hex 时间戳晚于最后一次编译。
2. KEY1 能切换 LED 混色显示/熄灭；KEY2 能控蜂鸣器响停。
3. **学生能说出**：按键最长等多久才响应（约 500ms）、按住键时为什么别的键没反应（死等释放独占 CPU）。
4. 能回答：GPIO 输入有哪四种模式？指南者按键为什么用浮空？`KEY_ON` 为什么是 1？

---

> **板书收尾**：
> **先对比库 → 写模块 → 挂工程 → 加路径**（模块接入四步）
> **输出写 BSRR，输入读 IDR**；**外部有电阻用浮空**
> **轮询的慢不是代码问题，是机制问题 —— 下回用中断治它**
