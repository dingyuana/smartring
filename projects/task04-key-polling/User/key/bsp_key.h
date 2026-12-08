#ifndef __BSP_KEY_H
#define __BSP_KEY_H

#include "stm32f10x.h"

/* 指南者板载按键：KEY1 = PA0，KEY2 = PC13
 * 硬件接法：按键一端接 GPIO，另一端接 3.3V；未按下时靠内部/外部下拉为低，
 *           按下后 GPIO 被拉到高电平 —— 所以 KEY_ON = 1。
 */
#define KEY1_GPIO_CLK     RCC_APB2Periph_GPIOA
#define KEY1_GPIO_PORT    GPIOA
#define KEY1_GPIO_PIN     GPIO_Pin_0

#define KEY2_GPIO_CLK     RCC_APB2Periph_GPIOC
#define KEY2_GPIO_PORT    GPIOC
#define KEY2_GPIO_PIN     GPIO_Pin_13

/* 有效电平：按下 = 高电平 */
#define KEY_ON            1
#define KEY_OFF           0

void   Key_GPIO_Config(void);
uint8_t Key_Scan(GPIO_TypeDef* GPIOx, uint16_t GPIO_Pin);

#endif /* __BSP_KEY_H */
