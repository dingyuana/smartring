# STM32 智能手环实训课程

面向大学生的 STM32 标准库实训课，以一个「智能手环」为贯穿项目，从点亮一个蜂鸣器开始，逐章叠加 GPIO、中断、串口、精确定时、传感器、RTOS、GUI、触摸、运动感知，最终形成可穿戴设备的完整原型。

- **硬件**：野火指南者开发板，主控 STM32F103VET6（512KB Flash / 64KB SRAM，HD 密度），板载 ILI9341 电阻触摸屏（物理 320×240，本课程 emWin 按竖屏 240×320 驱动）、RGB LED、蜂鸣器、按键、DHT11 插座、I2C 接口
- **软件**：Keil MDK-ARM v5（UV4）、STM32F10x 标准外设库、FreeRTOS v9.0.0、STemWin v5.22 OS 版
- **规模**：13 章已建成（约 33 课时）+ 1 章规划中，13 个独立 Keil 工程，每章一份教案 + 一个可下载 hex

课程主线：**裸机控制 → 中断与时序 → 传感器感知 → RTOS 调度 → GUI 与人机交互 → 运动感知 → 计步算法 → 上云**。

---

## 目录结构

```
smartband-training/
├── README.md                 本文件
├── lessons/                  13 份教案（每章一份 .md）
│   ├── task01-...md
│   └── ...
├── projects/                 13 个独立 Keil 工程（每任务一个，互不干扰）
│   ├── task02-buzzer-three-beeps/
│   ├── ...
│   ├── task12-imu-mpu6050/
│   └── task13-step-algorithm/
│       ├── Project/RVMDK(uv4)/iSO-STM32.uvprojx
│       ├── User/              自写模块，一个功能一个子目录
│       ├── Libraries/         标准库源码与头文件
│       └── Output/            编译产出的 .hex
└── tools/step-sim/           任务13 计步算法 PC 离线验证工具（真实代码副本 + 场景/参数扫描脚本）
```

> 任务 1 无独立工程，直接使用仓库根的 `D:/DY/stm32/Demo_Code` 纯净模板，**代码零改动**，只讲框架与库的使用。
>
> 每个工程内一律 `User/<功能>/bsp_xxx.c/.h` 分模块，`main.c` 只做编排。所有路径与文件名均为全英文 ASCII（中文路径会导致 hex 下载失败）。

---

## 章节目录

| 章 | 标题 | 课时 | 教案 | 工程目录 | 产出 hex |
|:--:|---|:--:|---|---|---|
| 1 | 项目框架与库的使用 | 2 | [task01](lessons/task01-project-framework-and-libraries.md) | `Demo_Code`（仓库根，零改动） | — |
| 2 | 蜂鸣器三声提示音 | 2 | [task02](lessons/task02-buzzer-three-beeps.md) | [task02-buzzer-three-beeps](projects/task02-buzzer-three-beeps/) | `Task02_Buzzer.hex` |
| 3 | RGB 三色 LED 混色循环 | 2 | [task03](lessons/task03-rgb-led.md) | [task03-rgb-led](projects/task03-rgb-led/) | `Task03_RGB_LED.hex` |
| 4 | GPIO 输入：按键轮询控制 LED 与蜂鸣器 | 2 | [task04](lessons/task04-key-polling.md) | [task04-key-polling](projects/task04-key-polling/) | `Task04_KeyPolling.hex` |
| 5 | EXTI 外部中断：按键从轮询到事件驱动 | 3 | [task05](lessons/task05-exti-interrupt.md) | [task05-exti-key](projects/task05-exti-key/) | `Task05_ExtiKey.hex` |
| 6 | USART 串口中断回显 | 2 | [task06](lessons/task06-usart-interrupt-echo.md) | [task06-usart-echo](projects/task06-usart-echo/) | `Task06_UsartEcho.hex` |
| 7 | SysTick 精确时基控制 LED | 2 | [task07](lessons/task07-systick-precision-led.md) | [task07-systick-led](projects/task07-systick-led/) | `Task07_SysTickLED.hex` |
| 8 | DHT11 温湿度采集 + 串口上报 | 3 | [task08](lessons/task08-dht11-serial-upload.md) | [task08-dht11-serial-upload](projects/task08-dht11-serial-upload/) | `Task08_DHT11Serial.hex` |
| 9 | FreeRTOS 多任务并行 | 4 | [task09](lessons/task09-freertos-multitask.md) | [task09-freertos-multitask](projects/task09-freertos-multitask/) | `Task09_FreeRTOSMulti.hex` |
| 10 | emWin 手环主界面 | 3 | [task10](lessons/task10-emwin-smartband-ui.md) | [task10-emwin-smartband-ui](projects/task10-emwin-smartband-ui/) | `Task10_EmWinSmartBandUI.hex` |
| 11 | 电阻触摸屏：两点校准 + FLASH 保存 | ≈3 | [task11](lessons/task11-touch-calibration.md) | [task11-touch-calibration](projects/task11-touch-calibration/) | `Task11_TouchCalibration.hex` |
| 12 | MPU6050 接口接入：I2C 总线 / 六轴原始数据上屏 | 2 | [task12](lessons/task12-imu-mpu6050.md) | [task12-imu-mpu6050](projects/task12-imu-mpu6050/) | `Task12_MPU6050Raw.hex` |
| 13 | 精准计步与算法 | 3 | [task13](lessons/task13-step-algorithm.md) | [task13-step-algorithm](projects/task13-step-algorithm/) | `Task13_StepAlgorithm.hex` |
| 14 | ESP8266 + OneNET MQTT 上云 | — | 规划中 | 未建设 | — |

> 任务 11 教案按 4 个 STEP 标注约 140 min，故计约 3 课时，未单独写明总课时。

---

## 各章任务说明

### 任务 1 · 项目框架与库的使用
读懂纯净模板的四层结构（启动文件 / CMSIS / FWlib / USER），讲清「库是什么、工程怎么把库编进来、自己该写什么、不该碰什么」。学生要能对照 `stm32f10x_conf.h` 说出外设总开关的作用，记住 `STM32F10X_HD` 与 `USE_STDPERIPH_DRIVER` 两个关键宏。**代码零改动**，只做认知建设，并立下后续所有任务的模块子目录规范。

### 任务 2 · 蜂鸣器三声提示音
PA8 高电平响，用空循环延时播放「短-短-长」提示音，循环 3 轮共 9 声后 `while(1);` 自锁停止（非无限播放）。重点是**新模块接入三步**：新建 `User/beep/` → 把 `.c` 挂进 `USER` 分组 → 加 IncludePath。标准库零新增。

### 任务 3 · RGB 三色 LED 混色循环
PB0/PB1/PB5 低电平有效，用函数指针数组 `color_cycle[]` 做循环表，依次显示红/绿/蓝/黄/紫/青/白/灭 8 色，每色约 500ms。复用任务 2 的 `delay/` 模块（只加一个宏）。注意与蜂鸣器**有效电平相反**。标准库零新增。

### 任务 4 · GPIO 输入：按键轮询
KEY1(PA0) 切 LED 混色显示开关，KEY2(PC13) 控蜂鸣器响停；按下为高电平、浮空输入。**故意做慢**：每色 500ms 空循环结束后才扫描一次，且 `Key_Scan()` 内 `while` 死等按键释放，按住键时系统停摆。用这个糟糕的体验为任务 5 的中断方案铺垫。标准库零新增。

### 任务 5 · EXTI 外部中断
KEY1→EXTI0、KEY2→EXTI13/EXTI15_10_IRQn，两键统一**上升沿**。ISR 写在 `main.c`（模板的 `stm32f10x_it.c` 未挂进工程），只置 `volatile` 标志并清挂起位；把 500ms 拆成 5×100ms 插入检查点，最坏响应从 500ms 降到 100ms。**全书首次真正新增库：`stm32f10x_exti.c`**。3 课时，中断原理（六步链路 / 向量表 / 压栈出栈 / NVIC 分组 / EXTI 线规则）是全书最重的一节。

### 任务 6 · USART 串口中断回显
USART1（PA9/TX、PA10/RX，经板载 CH340 到电脑）115200 8-N-1，RXNE 接收中断实现回显，并重定向 `printf`。把任务 5 学到的中断六步链路**换一个中断源再验证一遍**。新增 `stm32f10x_usart.c`。

### 任务 7 · SysTick 精确时基
用 CM3 内核 SysTick 产生 10us 节拍，让 LED 8 色循环每色**精确 500ms**，与任务 3 的空循环版直接对比（实测空循环 `Delay_us(1)` 实际 1.68us）。自写 `User/systick/`，标准库零新增（`SysTick_Config` 是 `core_cm3.h` 内联函数）。教学决策：先讲定时器，再讲对时序敏感的 DHT11。

### 任务 8 · DHT11 温湿度采集 + 串口上报
DATA=PE6，单总线 40bit 时序解析温湿度并经串口上报。已用 **SysTick 精确时基**重写（空循环 `bsp_delay.c` 移出工程、保留作对照，`bsp_dht11.c` 时序逻辑零改动）。关键经验：读 DHT11 时**不能用 `__disable_irq()` 关总中断**（会连 SysTick 一起关导致死锁），改用 `NVIC_DisableIRQ()` 只屏蔽 USART1 / EXTI0 / EXTI15_10。标准库零新增。3 课时。

### 任务 9 · FreeRTOS 多任务并行
**课程分水岭**：从裸机 super-loop 转向 RTOS 调度器。移植 FreeRTOS v9.0.0（`heap_4.c`），建 5 个任务（LED / Beep / Key / Uart / DHT11）+ 3 个队列 + 1 个 printf 互斥量，讲清队列、互斥量、临界区、任务优先级。DHT11 的 us 时序第三次演进为 **DWT->CYCCNT**（SysTick 已被 RTOS 接管）。4 课时。三个必踩坑：SVC/PendSV 向量宏映射、`configUSE_MUTEXES=1`、ISR 调 FromISR API 的抢占优先级约束（PriorityGroup_4 + 抢占 6）。标准库零新增，新增的是 FreeRTOS 源码。

### 任务 10 · emWin 手环主界面
FSMC Bank1 NORSRAM1 并口驱动 ILI9341（竖屏 240×320 RGB565），接入 STemWin v5.22 **OS 版库** `STemWin522_CM3_OS_Keil.lib` + `GUI_X_FreeRTOS.c`，把手环数据从串口搬到屏幕上。内存账：FreeRTOS heap 36→20KB、`GUI_NUMBYTES` 32KB。新增 `stm32f10x_fsmc.c`。四个必踩坑：`xPortSysTickHandler` 未映射导致 CPU 焊死、`vTaskDelete()` 写在退出临界区之前、背光须在 `GUI_Init()` **之后**开、DHT11 判位用 `vTaskSuspendAll()` 保护。

### 任务 11 · 电阻触摸屏与两点校准
XPT2046 模拟 SPI（PD13=CS / PE0=CLK / PE2=MOSI / PE3=MISO / PE4=INT）读 12bit AD 值，自写线性映射层做两点校准，画红十字引导点击，参数带 magic + 校验存入 FLASH 最后一页 `0x0807F800`，上电自动加载。主界面 / About 两页触摸热点切页，按键作备份输入。**两点校准仅在本章使用，任务 12 起上电跳过该流程**（全项目约定第 7 条）。**放弃 emWin 的 `GUI_TOUCH_*`**（量程宏编进预编译 `.lib`，改头文件无效，且会截断 12bit）。新增 `stm32f10x_flash.c`。

### 任务 12 · MPU6050 接口接入（6 轴原始数据上屏）
PB6=SCL / PB7=SDA **GPIO 模拟 I2C** 驱动六轴传感器，100Hz 采样，三页 UI 直接显示 Acc/Gyro 六个**原始码值**。**本章不含任何计步逻辑**——老丁把「硬件接入」与「算法」拆成两步，先让数据可信。零新增标准库，核心概念题是「通信协议 ≠ 片上外设」。关键决策：`SMPLRT_DIV=0x09`（100Hz）、`CONFIG=0x03`（DLPF 44Hz，保留步态峰值为下一章铺路）、采样必须 `vTaskDelayUntil`；7 位地址 `0x68` **必须左移 1 位**成 `0xD0/0xD1`，写成 0x68 会全总线无应答、WHO_AM_I=0xFF（排障第一查）。同时讲清「有 SCL 时钟线的 I2C 不需要 `vTaskSuspendAll`，而靠脉宽传数据的 DHT11 需要」。另加 **200ms 全 0 自愈**：连续 20 次三轴全 0 判为 MPU 复位后进 SLEEP，自动重初始化并打串口日志，显示真实数据不做冻结。

### 任务 13 · 精准计步与算法
**全课程唯一的纯软件章节**，一行硬件都不改。在任务 12 已验过的数据上：算 L1 合幅值 `|ax|+|ay|+|az|`、**60 点滑窗**动态阈值 `(max+min)/2`、静止保护；针对演示版「过阈值上升沿即 +1」的三个漏洞，加**双边迟滞 / 峰值幅度确认 / 最小步间隔**三道闸，把「某一刻 +1」改成「一个完整峰确认 +1」。串口输出 `mag` / `thr` / `peak` 曲线做**实测标定**，把经验参数调成实测值——最终定版 `WIN_LEN=60 / MIN_AMP=3000 / HYST=600 / MIN_PEAK=600 / MIN_INTERVAL=30`，由 `tools/step-sim/` 的 6 场景离线验证 + 25 组参数扫描确定（静止/微振动 0、常速 50/50、慢走 29/30、快走 60/60）。量化验收：走 50 步误差 ≤5%、静止 30 秒零误计、慢走快走都跟上。零新增标准库（根本不需要库），新增自写 `User/step/bsp_step.c`。

### 任务 14 · 上云（规划中）
ESP8266 + OneNET MQTT，把温湿度、步数等数据上报云平台。**尚未建设**，评估与工程、教案待产出。

---

## 标准库变化总表

以**上一任务工程**为基准逐项对比，是本项目每章的硬性教学动作。零新增也必须写明原因。

| 章 | FWLB 分组变化 | 说明 |
|:--:|---|---|
| 1 | `misc.c` + `stm32f10x_gpio.c` + `stm32f10x_rcc.c` | 模板基线（磁盘上有 23 个 `.c`，其余未挂=不编译） |
| 2 | 零新增 | 蜂鸣器只用 GPIO_SetBits/ResetBits |
| 3 | 零新增 | 复用已挂的 gpio.c + rcc.c |
| 4 | 零新增 | `GPIO_ReadInputDataBit` 在已挂的 gpio.c 里 |
| 5 | **+ `stm32f10x_exti.c`** | 首次新增；`GPIO_EXTILineConfig` 属 gpio.c、`NVIC_Init` 属 misc.c、AFIO 时钟属 rcc.c，均非新库 |
| 6 | **+ `stm32f10x_usart.c`** | 管串口收发与中断标志 |
| 7 | 零新增 | `SysTick_Config` 是 `core_cm3.h` 内联，不占标准库 |
| 8 | 零新增 | 复用 SysTick；空循环 delay 移出工程，属自写模块调整 |
| 9 | 零新增（标准库） | 新增的是 FreeRTOS v9.0.0 三层源码，不是 ST 官方库 |
| 10 | **+ `stm32f10x_fsmc.c`** | 另加 STemWin OS 版 `.lib` 预编译库 |
| 11 | **+ `stm32f10x_flash.c`** | FLASH 页擦写存校准参数；未挂 spi.c（触摸走 GPIO 模拟） |
| 12 | 零新增 | I2C 走 GPIO 模拟，未挂 `stm32f10x_i2c.c` |
| 13 | 零新增（**纯软件**） | 算法只做整数运算与状态机，除 `stm32f10x.h` 类型外无任何外设依赖；新增自写 `User/step/bsp_step.c` 挂 USER |
| 14 | — | 规划中，待评估 |

> 区分清楚：「**库文件**」= ST 官方 `Libraries/FWlib/src/*.c`（挂 `FWLB` 分组）；「**自写模块**」= `User/**/bsp_xxx.c`（挂 `USER` 分组）。多了 `.c` 文件不等于库增加。

---

## 全项目约定

1. **全英文路径与文件名**：目录名、文件名、`TargetName`、`IncludePath`、hex 输出路径一律 ASCII，禁止中文与全角字符。
2. **每任务独立工程**：从上一任务复制一份再改，绝不覆盖；功能分目录，`main.c` 只做编排。
3. **每个新项目必做库变化对比**：逐项对比 FWLB / CMSIS 分组、`FWlib/src` 数量、`USER` 分组、IncludePath；零新增也要写明原因。
4. **编译验证**：`C:/Keil_v5/UV4/UV4.exe -j0 -b <uvprojx> -o <build.log>`，必须 **0 Error / 0 Warning**；检查 `.uvprojx` 已勾 `<CreateHexFile>1</CreateHexFile>`，且 hex 时间戳晚于本次编译（别下载遗留旧 hex）。
5. **不主动烧录**：交付止于「编译产出正确 hex + 报告路径」，烧录由授课者手动完成。
6. **知识点复用**：同一知识点不允许两处各写一份，每章教案末尾附「复用映射表」，能引用知识库卡片就不重写。
7. **任务 11 之后不做触摸校准**（2026-12-09 老丁确认）：两点校准 + FLASH 持久化只在任务 11 讲一次。任务 12 起所有工程 `GUI_Init()` 后直接进主界面，不再判 `Touch_LoadCal()`、不再调 `Touch_Calibrate()`；校准代码保留在 `User/touch/` 作教学资产但不链接，触摸走默认粗略映射，KEY 仍作备份。任务 14 及后续章节同样遵守。

---

## 编译与验证

```bash
C:/Keil_v5/UV4/UV4.exe -j0 -b "D:/DY/stm32/smartband-training/projects/task12-imu-mpu6050/Project/RVMDK(uv4)/iSO-STM32.uvprojx" -o build.log
```

所有工程的 Keil 工程文件名均为 `iSO-STM32.uvprojx`（沿用模板名），hex 输出在各自 `Output/` 下，文件名见上表。

---

## 当前状态与待办

- 任务 1~13 已完成，全部通过 0 Error / 0 Warning 编译验证，hex 均已生成；全部源码与教案已提交 GitHub（`dingyuana/smartring`，main）。
- 任务 11 触摸定版（`CALGUARD` 版）：两点校准 `(828,3282)/(3287,630)` 稳定、About 翻页通过，校准值存 FLASH `0x0807F800`。任务 12 / 13 按约定移除上电校准流程，上电直接进主界面（2026-12-09 重编译，0E/0W）。
- 任务 12 已加 MPU6050 地址左移修复（`0xD0/0xD1`）+ 200ms 全 0 自愈（复位进 SLEEP 后自动重初始化，显示真实数据不冻结）。**硬件遗留**：GY-521 模块 3.3V 供电偶发复位，芯片本体耐压 ≤3.46V，待换芯片或加电容验证，暂不影响教学进度。
- 任务 13 计步参数已用 `tools/step-sim/` 离线定版：`STEP_WIN_LEN`(60) / `STEP_MIN_AMP`(3000) / `STEP_HYST`(600) / `STEP_MIN_PEAK`(600) / `STEP_MIN_INTERVAL`(30)。上板走 50 步实测标定仍待做，教案 STEP 3 给了标定方法与调整方向表。
- I2C 底层**继续保留 GPIO 模拟方案**（评估结论：协议层已合规，换片上 I2C 外设收益不足以抵消 F103 BUSY 死锁风险与教案改写成本）。
- 任务 14（ESP8266 + OneNET MQTT 上云）为下一个建设目标，评估尚未产出。
