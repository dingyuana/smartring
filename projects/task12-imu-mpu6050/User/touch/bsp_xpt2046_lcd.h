/**
  ******************************************************************************
  * @file    bsp_xpt2046_lcd.h
  * @brief   XPT2046 电阻触摸屏驱动（GPIO 模拟 SPI）
  * @note    搬运自野火 8.STM32-ISO-MINI_emWin_Touch 例程，做了两处整理：
  *          ① 通道宏改名成真实语义（原例程 CHANNEL_X 与注释是反的，容易看晕）
  *          ② 去掉对 bsp_ili9341_lcd.h 的依赖（触摸驱动不需要碰 LCD 驱动）
  *
  *          【引脚】全部与已有模块零冲突：
  *            CS  = PD13        CLK = PE0
  *            MOSI= PE2         MISO= PE3
  *            INT = PE4（低电平=有触摸）
  ******************************************************************************
  */
#ifndef __BSP_XPT2046_LCD_H
#define __BSP_XPT2046_LCD_H

#include "stm32f10x.h"

/* ------------------------- 触摸中断引脚（PEN IRQ） ------------------------- */
#define macXPT2046_INT_GPIO_CLK         RCC_APB2Periph_GPIOE
#define macXPT2046_INT_GPIO_PORT        GPIOE
#define macXPT2046_INT_GPIO_PIN         GPIO_Pin_4
#define macXPT2046_INT_Read()           GPIO_ReadInputDataBit(macXPT2046_INT_GPIO_PORT, macXPT2046_INT_GPIO_PIN)
#define macXPT2046_INT_ActiveLevel      0        /* 低电平有效：按下时为 0 */

/* ------------------------- 模拟 SPI 引脚 ------------------------- */
#define macXPT2046_SPI_GPIO_CLK         (RCC_APB2Periph_GPIOE | RCC_APB2Periph_GPIOD)

#define macXPT2046_SPI_CS_PIN           GPIO_Pin_13
#define macXPT2046_SPI_CS_PORT          GPIOD

#define macXPT2046_SPI_CLK_PIN          GPIO_Pin_0
#define macXPT2046_SPI_CLK_PORT         GPIOE

#define macXPT2046_SPI_MOSI_PIN         GPIO_Pin_2
#define macXPT2046_SPI_MOSI_PORT        GPIOE

#define macXPT2046_SPI_MISO_PIN         GPIO_Pin_3
#define macXPT2046_SPI_MISO_PORT        GPIOE

/* ------------------------- 位操作宏 ------------------------- */
#define macXPT2046_CS_ENABLE()          GPIO_ResetBits(macXPT2046_SPI_CS_PORT,   macXPT2046_SPI_CS_PIN)
#define macXPT2046_CS_DISABLE()         GPIO_SetBits  (macXPT2046_SPI_CS_PORT,   macXPT2046_SPI_CS_PIN)

#define macXPT2046_CLK_HIGH()           GPIO_SetBits  (macXPT2046_SPI_CLK_PORT,  macXPT2046_SPI_CLK_PIN)
#define macXPT2046_CLK_LOW()            GPIO_ResetBits(macXPT2046_SPI_CLK_PORT,  macXPT2046_SPI_CLK_PIN)

#define macXPT2046_MOSI_1()             GPIO_SetBits  (macXPT2046_SPI_MOSI_PORT, macXPT2046_SPI_MOSI_PIN)
#define macXPT2046_MOSI_0()             GPIO_ResetBits(macXPT2046_SPI_MOSI_PORT, macXPT2046_SPI_MOSI_PIN)

#define macXPT2046_MISO()               GPIO_ReadInputDataBit(macXPT2046_SPI_MISO_PORT, macXPT2046_SPI_MISO_PIN)

/* ------------------------- 通道控制字 -------------------------
 * XPT2046 控制字格式：1 A2 A0 MODE SER/DFR PD1 PD0
 *   0xD0 = 1101 0000 -> A2A0=101 读 X 坐标
 *   0x90 = 1001 0000 -> A2A0=001 读 Y 坐标
 * ★ 注意：野火原例程把 0x90 命名为 CHANNEL_X，名字和实际通道是反的。
 *   一律以实测为准，下面按真实语义命名。                        */
#define XPT2046_CMD_READ_X              0xD0
#define XPT2046_CMD_READ_Y              0x90

/* ------------------------- 对外接口 ------------------------- */
void     XPT2046_Init(void);
uint16_t XPT2046_ReadAdc_Single(uint8_t ucCmd);     /* 单次采样，不滤波 */
uint16_t XPT2046_ReadAdc_Fliter(uint8_t ucCmd);     /* 3 次采样取中值，按下才有效 */

#endif /* __BSP_XPT2046_LCD_H */
