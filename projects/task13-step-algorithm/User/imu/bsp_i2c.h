/**
  ******************************************************************************
  * @file    bsp_i2c.h
  * @brief   Task12 · GPIO 模拟 I2C 主机（软件 I2C）
  * @note    【为什么不用硬件 I2C】
  *          ① 引脚只要两根普通 GPIO，换引脚改 4 行宏即可；
  *          ② 时序完全由代码控制，出问题能用逻辑分析仪逐位对，
  *             而硬件 I2C 的时序藏在寄存器里，卡住很难查（F103 的 I2C
  *             还有著名的 BUSY 位死锁问题）；
  *          ③ 教学上能直接讲清起始位/应答位/停止位到底是什么波形。
  *          代价：占用 CPU，速率约 200kHz（够 MPU6050 用）。
  *
  *          【库变化】零新增标准库——全程只用 GPIO_SetBits/ResetBits，
  *          都在已挂的 stm32f10x_gpio.c 里。没有挂 stm32f10x_i2c.c，
  *          因为本任务根本不用 STM32 的 I2C 外设。
  *
  *          【引脚】PB6 = SCL，PB7 = SDA（板载 I2C 接口，开漏输出）
  *          这两根线同时挂着板上的 EEPROM（AT24C02，地址 0x50），
  *          靠 7 位地址区分从设备，互不干扰。
  ******************************************************************************
  */
#ifndef __BSP_I2C_H
#define __BSP_I2C_H

#include "stm32f10x.h"

/* I2C 读写的方向位：拼在 7 位地址的最低位 */
#define I2C_WR      0
#define I2C_RD      1

/* ★ 只需改这 4 行即可换到别的引脚 */
#define BSP_I2C_GPIO_PORT   GPIOB
#define BSP_I2C_GPIO_CLK    RCC_APB2Periph_GPIOB
#define BSP_I2C_SCL_PIN     GPIO_Pin_6
#define BSP_I2C_SDA_PIN     GPIO_Pin_7

void    BSP_I2C_Init(void);
void    BSP_I2C_Start(void);
void    BSP_I2C_Stop(void);
void    BSP_I2C_SendByte(uint8_t byte);
uint8_t BSP_I2C_ReadByte(uint8_t ack);
uint8_t BSP_I2C_WaitAck(void);
void    BSP_I2C_Ack(void);
void    BSP_I2C_NAck(void);
uint8_t BSP_I2C_CheckDevice(uint8_t addr);
void    BSP_I2C_ScanBus(void);

#endif /* __BSP_I2C_H */
