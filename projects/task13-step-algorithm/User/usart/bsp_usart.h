#ifndef __BSP_USART_H
#define __BSP_USART_H

#include "stm32f10x.h"
#include <stdio.h>

/* ---------------------------------------------------------------------------
 * USART1 硬件映射（指南者开发板）
 *   TX = PA9  -> 板载 CH340 -> USB 转串口，接电脑串口助手
 *   RX = PA10 <- 板载 CH340 <- 电脑串口助手
 *   USART1 挂在 APB2；默认引脚无需 AFIO 重映射，因此不开 AFIO 时钟
 *   （与任务 5 的 EXTI 必须开 AFIO 不同 —— 这是本任务的关键对比点）
 * ------------------------------------------------------------------------- */
#define DEBUG_USARTx              USART1
#define DEBUG_USART_CLK           RCC_APB2Periph_USART1
#define DEBUG_USART_GPIO_CLK      RCC_APB2Periph_GPIOA
#define DEBUG_USART_TX_PORT       GPIOA
#define DEBUG_USART_TX_PIN        GPIO_Pin_9
#define DEBUG_USART_RX_PORT       GPIOA
#define DEBUG_USART_RX_PIN        GPIO_Pin_10
#define DEBUG_USART_IRQn          USART1_IRQn
#define DEBUG_USART_BAUDRATE      ((uint32_t)115200)

void USART1_Config(void);
void USART1_SendByte(uint8_t ch);

#endif /* __BSP_USART_H */
