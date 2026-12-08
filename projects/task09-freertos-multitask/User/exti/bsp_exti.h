#ifndef __BSP_EXTI_H
#define __BSP_EXTI_H

#include "stm32f10x.h"

/* ---------------------------------------------------------------------------
 * 中断按键硬件映射（指南者）
 *   KEY1 = PA0  -> EXTI0  -> EXTI0_IRQn
 *   KEY2 = PC13 -> EXTI13 -> EXTI15_10_IRQn（10~15 共用同一中断向量）
 *   按键按下为高电平 -> 统一用上升沿触发（本任务刻意与官方例程 KEY2 下降沿不同）
 * ------------------------------------------------------------------------- */
#define KEY1_INT_GPIO_PORT       GPIOA
#define KEY1_INT_GPIO_CLK        (RCC_APB2Periph_GPIOA | RCC_APB2Periph_AFIO)
#define KEY1_INT_GPIO_PIN        GPIO_Pin_0
#define KEY1_INT_EXTI_PORTSOURCE GPIO_PortSourceGPIOA
#define KEY1_INT_EXTI_PINSOURCE  GPIO_PinSource0
#define KEY1_INT_EXTI_LINE       EXTI_Line0
#define KEY1_INT_EXTI_IRQ        EXTI0_IRQn

#define KEY2_INT_GPIO_PORT       GPIOC
#define KEY2_INT_GPIO_CLK        (RCC_APB2Periph_GPIOC | RCC_APB2Periph_AFIO)
#define KEY2_INT_GPIO_PIN        GPIO_Pin_13
#define KEY2_INT_EXTI_PORTSOURCE GPIO_PortSourceGPIOC
#define KEY2_INT_EXTI_PINSOURCE  GPIO_PinSource13
#define KEY2_INT_EXTI_LINE       EXTI_Line13
#define KEY2_INT_EXTI_IRQ        EXTI15_10_IRQn

void EXTI_Key_Config(void);

#endif /* __BSP_EXTI_H */
