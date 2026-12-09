/**
  ******************************************************************************
  * @file    bsp_i2c.c
  * @brief   Task12 · GPIO 模拟 I2C 主机实现
  * @note    【时序关键】I2C 是"开漏 + 外部上拉"的线与总线：
  *            · 写 1 不是真的输出高电平，而是"释放总线"，由上拉电阻拉高；
  *            · 所以 GPIO 必须配成 GPIO_Mode_Out_OD（开漏输出），
  *              配成推挽会把总线拉死在低电平，从设备永远不应答。
  *          起始位 = SCL 高电平期间 SDA 由高变低；
  *          停止位 = SCL 高电平期间 SDA 由低变高。
  ******************************************************************************
  */
#include "bsp_i2c.h"
#include <stdio.h>      /* BSP_I2C_ScanBus 里要 printf */

/* 直接写寄存器（BSRR 置位 / BRR 复位），比 GPIO_SetBits 函数调用快得多，
   200kHz 的时序靠的就是这点速度。 */
#define I2C_SCL_1()     (BSP_I2C_GPIO_PORT->BSRR = BSP_I2C_SCL_PIN)
#define I2C_SCL_0()     (BSP_I2C_GPIO_PORT->BRR  = BSP_I2C_SCL_PIN)
#define I2C_SDA_1()     (BSP_I2C_GPIO_PORT->BSRR = BSP_I2C_SDA_PIN)
#define I2C_SDA_0()     (BSP_I2C_GPIO_PORT->BRR  = BSP_I2C_SDA_PIN)
#define I2C_SDA_READ()  ((BSP_I2C_GPIO_PORT->IDR & BSP_I2C_SDA_PIN) != 0)

/**
  * @brief  I2C 位延时
  * @note   循环 10 次，72MHz 下 SCL 约 200kHz（野火用逻辑分析仪实测的数值）。
  *         ★ 循环变量必须加 volatile，否则 -O2 会把这个空循环整个优化掉，
  *           SCL 频率飙到几 MHz，MPU6050 直接不认。
  */
static void i2c_Delay(void)
{
    volatile uint8_t i;
    for (i = 0; i < 10; i++);
}

/**
  * @brief  初始化 I2C 引脚（开漏输出）并复位总线
  */
void BSP_I2C_Init(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;

    RCC_APB2PeriphClockCmd(BSP_I2C_GPIO_CLK, ENABLE);

    GPIO_InitStructure.GPIO_Pin   = BSP_I2C_SCL_PIN | BSP_I2C_SDA_PIN;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_InitStructure.GPIO_Mode  = GPIO_Mode_Out_OD;   /* ★ 开漏，不能是推挽 */
    GPIO_Init(BSP_I2C_GPIO_PORT, &GPIO_InitStructure);

    /* 上电时总线状态可能不确定（比如上一次复位时正在传半个字节），
       先补一个停止位，把所有从设备踢回待机状态 */
    BSP_I2C_Stop();
}

/**
  * @brief  起始信号：SCL 高电平期间，SDA 由高变低
  */
void BSP_I2C_Start(void)
{
    I2C_SDA_1();
    I2C_SCL_1();
    i2c_Delay();
    I2C_SDA_0();        /* ★ 这一下降沿就是起始位 */
    i2c_Delay();
    I2C_SCL_0();
    i2c_Delay();
}

/**
  * @brief  停止信号：SCL 高电平期间，SDA 由低变高
  */
void BSP_I2C_Stop(void)
{
    I2C_SDA_0();
    I2C_SCL_1();
    i2c_Delay();
    I2C_SDA_1();        /* ★ 这一上升沿就是停止位 */
    i2c_Delay();
}

/**
  * @brief  发送 1 字节（高位先发，MSB first）
  * @note   SCL 低电平期间准备数据，SCL 高电平期间从设备采样——
  *         所以数据必须在 SCL 拉高之前就摆好。
  */
void BSP_I2C_SendByte(uint8_t byte)
{
    uint8_t i;

    for (i = 0; i < 8; i++)
    {
        if (byte & 0x80)
            I2C_SDA_1();
        else
            I2C_SDA_0();

        i2c_Delay();
        I2C_SCL_1();
        i2c_Delay();
        I2C_SCL_0();

        if (i == 7)
            I2C_SDA_1();    /* 末位发完释放总线，把 SDA 让给从设备的 ACK */

        byte <<= 1;
        i2c_Delay();
    }
}

/**
  * @brief  接收 1 字节
  * @param  ack  : 1 = 读完回 ACK（还要继续读）；0 = 回 NACK（最后一个字节）
  */
uint8_t BSP_I2C_ReadByte(uint8_t ack)
{
    uint8_t i;
    uint8_t value = 0;

    for (i = 0; i < 8; i++)
    {
        value <<= 1;
        I2C_SCL_1();        /* 从设备在 SCL 高电平期间摆好数据 */
        i2c_Delay();
        if (I2C_SDA_READ())
            value++;
        I2C_SCL_0();
        i2c_Delay();
    }

    if (ack)
        BSP_I2C_Ack();
    else
        BSP_I2C_NAck();

    return value;
}

/**
  * @brief  等待从设备应答
  * @retval 0 = 收到 ACK（设备在）；1 = 无应答（设备不在或地址错）
  */
uint8_t BSP_I2C_WaitAck(void)
{
    uint8_t re;

    I2C_SDA_1();        /* 主机释放 SDA，让从设备拉低表示 ACK */
    i2c_Delay();
    I2C_SCL_1();
    i2c_Delay();

    re = I2C_SDA_READ() ? 1 : 0;

    I2C_SCL_0();
    i2c_Delay();

    return re;
}

/**
  * @brief  主机回 ACK（SDA 拉低一个时钟）
  */
void BSP_I2C_Ack(void)
{
    I2C_SDA_0();
    i2c_Delay();
    I2C_SCL_1();
    i2c_Delay();
    I2C_SCL_0();
    i2c_Delay();
    I2C_SDA_1();
}

/**
  * @brief  主机回 NACK（SDA 保持高，表示"不读了"）
  */
void BSP_I2C_NAck(void)
{
    I2C_SDA_1();
    i2c_Delay();
    I2C_SCL_1();
    i2c_Delay();
    I2C_SCL_0();
    i2c_Delay();
}

/**
  * @brief  探测某个 7 位地址上是否有设备
  * @retval 0 = 存在，1 = 不存在
  */
uint8_t BSP_I2C_CheckDevice(uint8_t addr)
{
    uint8_t ack;

    BSP_I2C_Start();
    BSP_I2C_SendByte((addr << 1) | I2C_WR);   /* ★ 7 位地址必须左移 1 位，低位才是 R/W */
    ack = BSP_I2C_WaitAck();
    BSP_I2C_Stop();

    return ack;
}

/**
  * @brief  扫描 0x08~0x77 整条总线，串口打印找到的设备
  * @note   调试神器：接线对不对、器件坏没坏，扫一遍立刻知道。
  *         板上正常应该看到 0x50（EEPROM）和 0x68（MPU6050）。
  */
void BSP_I2C_ScanBus(void)
{
    uint8_t addr;

    printf("\r\n[I2C] scanning bus 0x08~0x77 ...\r\n");
    for (addr = 0x08; addr <= 0x77; addr++)
    {
        if (BSP_I2C_CheckDevice(addr) == 0)
            printf("[I2C] device found: 0x%02X\r\n", addr);
    }
    printf("[I2C] scan done\r\n");
}
