/**
  ******************************************************************************
  * @file    bsp_exti.c
  * @brief   EXTI 外部中断 · 按键配置（替代任务 4 的轮询 key 模块）
  * @note    本文件负责「中断怎么配置」；中断服务函数 ISR 写在 main.c
  *          （模板的 stm32f10x_it.c 未挂进 Keil 工程，写在那里不会生效）。
  ******************************************************************************
  */
#include "bsp_exti.h"

/**
  * @brief  配置 NVIC：优先级分组 + 两个中断通道
  * @note   【中断重点1】抢占优先级 vs 子优先级
  *         - 抢占优先级：能否打断正在执行的其他中断（嵌套）
  *         - 子优先级：同时挂起时谁先响应
 *         CM3 用 4 位表示优先级。【★ FreeRTOS 硬约束】本 ISR 要调用
 *         xQueueSendFromISR()，抢占优先级数值必须 ≥ configLIBRARY_MAX_SYSCALL(5)。
 *         改 PriorityGroup_4（4 位抢占、0 位子），抢占设 6（比内核临界区低一级）。
 */
static void NVIC_Configuration(void)
{
    NVIC_InitTypeDef NVIC_InitStructure;

    NVIC_PriorityGroupConfig(NVIC_PriorityGroup_4);

    /* KEY1 -> EXTI0 */
    NVIC_InitStructure.NVIC_IRQChannel                   = KEY1_INT_EXTI_IRQ;
    NVIC_InitStructure.NVIC_IRQChannelPreemptionPriority = 6;
    NVIC_InitStructure.NVIC_IRQChannelSubPriority        = 0;
    NVIC_InitStructure.NVIC_IRQChannelCmd                = ENABLE;
    NVIC_Init(&NVIC_InitStructure);

    /* KEY2 -> EXTI15_10，复用上面的优先级参数 */
    NVIC_InitStructure.NVIC_IRQChannel = KEY2_INT_EXTI_IRQ;
    NVIC_Init(&NVIC_InitStructure);
}

/**
  * @brief  配置按键为 EXTI 中断输入
  * @note   【中断重点2】完整链路（四步缺一不可）：
  *         ① 开 GPIO + AFIO 时钟（AFIO 负责把引脚映射到 EXTI 线）
  *         ② GPIO 设为输入（浮空，外部有下拉电阻）
  *         ③ GPIO_EXTILineConfig() 把 PA0/PC13 映射到 EXTI0/EXTI13
  *         ④ EXTI_Init() 设中断模式 + 上升沿 + 使能
  *         最后 NVIC_Configuration() 开中断通道 —— 没有 NVIC 使能，中断不会触发。
  */
void EXTI_Key_Config(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;
    EXTI_InitTypeDef EXTI_InitStructure;

    /* ① 开时钟：GPIO 端口 + AFIO（EXTI 映射要经过 AFIO） */
    RCC_APB2PeriphClockCmd(KEY1_INT_GPIO_CLK | KEY2_INT_GPIO_CLK, ENABLE);

    /* ② NVIC 配置：使能中断通道、设优先级 */
    NVIC_Configuration();

    /* ---------------- KEY1 = PA0 -> EXTI0 ---------------- */
    GPIO_InitStructure.GPIO_Pin  = KEY1_INT_GPIO_PIN;
    GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IN_FLOATING;
    GPIO_Init(KEY1_INT_GPIO_PORT, &GPIO_InitStructure);

    /* ③ AFIO 映射：PA0 -> EXTI0 */
    GPIO_EXTILineConfig(KEY1_INT_EXTI_PORTSOURCE, KEY1_INT_EXTI_PINSOURCE);

    /* ④ EXTI 配置：中断模式 + 上升沿（按下触发） */
    EXTI_InitStructure.EXTI_Line    = KEY1_INT_EXTI_LINE;
    EXTI_InitStructure.EXTI_Mode    = EXTI_Mode_Interrupt;
    EXTI_InitStructure.EXTI_Trigger = EXTI_Trigger_Rising;
    EXTI_InitStructure.EXTI_LineCmd = ENABLE;
    EXTI_Init(&EXTI_InitStructure);

    /* ---------------- KEY2 = PC13 -> EXTI13 ---------------- */
    GPIO_InitStructure.GPIO_Pin  = KEY2_INT_GPIO_PIN;
    GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IN_FLOATING;
    GPIO_Init(KEY2_INT_GPIO_PORT, &GPIO_InitStructure);

    /* ③ AFIO 映射：PC13 -> EXTI13 */
    GPIO_EXTILineConfig(KEY2_INT_EXTI_PORTSOURCE, KEY2_INT_EXTI_PINSOURCE);

    /* ④ EXTI 配置：同样上升沿（本任务刻意统一，官方例程 KEY2 用下降沿） */
    EXTI_InitStructure.EXTI_Line = KEY2_INT_EXTI_LINE;
    EXTI_Init(&EXTI_InitStructure);   /* 其余字段沿用 KEY1 配置 */
}
