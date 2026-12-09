/**
  ******************************************************************************
  * @file    bsp_mpu6050.c
  * @brief   Task12 · MPU6050 驱动实现
  * @note    【一次 burst 读 14 字节】
  *         加速度(6) + 温度(2) + 陀螺仪(6) 在寄存器里是连排的：
  *             0x3B~0x40  ACCEL_X/Y/Z
  *             0x41~0x42  TEMP
  *             0x43~0x48  GYRO_X/Y/Z
  *         所以只发一次起始位 + 一次寄存器地址，然后连续读 14 字节，
  *         比分开读三次少两次总线往返，也保证 6 轴数据来自同一时刻
  *         （分开读的话中间可能插进一次新的采样，姿态算出来会歪）。
  ******************************************************************************
  */
#include "bsp_mpu6050.h"
#include "bsp_delay.h"
#include <stdio.h>

/**
  * @brief  写一个寄存器
  * @note   I2C 写时序：START → 地址+W → 寄存器号 → 数据 → STOP
  */
void MPU6050_WriteReg(uint8_t reg, uint8_t val)
{
    BSP_I2C_Start();
    BSP_I2C_SendByte((MPU6050_ADDR << 1) | I2C_WR);  /* 0x68<<1 = 0xD0 */
    BSP_I2C_WaitAck();
    BSP_I2C_SendByte(reg);
    BSP_I2C_WaitAck();
    BSP_I2C_SendByte(val);
    BSP_I2C_WaitAck();
    BSP_I2C_Stop();
}

/**
  * @brief  连续读多个寄存器
  * @note   读时序比写多一个"重复起始位"：
  *         START → 地址+W → 寄存器号 → **重复 START** → 地址+R → 连续读 n 字节 → STOP
  *         最后 1 字节回 NACK，告诉从设备"别再加了"。
  */
/* ===== 诊断用（ACKDIAG 版）：只统计、只打印，不改变任何读写时序与数据 =====
   aW  = 写设备地址 0xD0 后的 ACK（0=应答，1=无应答）
   aReg= 写寄存器号后的 ACK
   aR  = 读设备地址 0xD1 后的 ACK
   zero= 本次读出的 len 字节是否全 0（MPU6050 失步的典型症状）*/
uint8_t  g_ack_last_aW   = 0;   /* 最近一次 burst 读的三个 ACK，供 imu_task 每秒打印 */
uint8_t  g_ack_last_aReg = 0;
uint8_t  g_ack_last_aR   = 0;
uint8_t  g_ack_last_zero = 0;
uint32_t g_ack_event     = 0;   /* 累计异常次数 */

void MPU6050_ReadData(uint8_t reg, uint8_t *buf, uint16_t len)
{
    uint16_t i;
    uint8_t  aW, aReg, aR;
    uint8_t  all_zero = 1;

    BSP_I2C_Start();
    BSP_I2C_SendByte((MPU6050_ADDR << 1) | I2C_WR);  /* 0x68<<1 = 0xD0 */
    aW   = BSP_I2C_WaitAck();   /* 诊断：接住返回值（原代码直接丢弃） */
    BSP_I2C_SendByte(reg);
    aReg = BSP_I2C_WaitAck();
    BSP_I2C_Start();                        /* ★ 重复起始位，方向换成"读" */
    BSP_I2C_SendByte((MPU6050_ADDR << 1) | I2C_RD);  /* 0x68<<1|1 = 0xD1 */
    aR   = BSP_I2C_WaitAck();

    for (i = 0; i < len; i++)
    {
        /* 最后一个字节回 NACK，其余回 ACK */
        buf[i] = BSP_I2C_ReadByte((i == (len - 1)) ? 0 : 1);
        if (buf[i] != 0)
            all_zero = 0;
    }

    BSP_I2C_Stop();

    /* 更新全局状态（imu_task 每秒打印一行，形成正常/异常对照） */
    g_ack_last_aW   = aW;
    g_ack_last_aReg = aReg;
    g_ack_last_aR   = aR;
    g_ack_last_zero = all_zero;

    /* ★ printf 必须放在 STOP 之后——绝不能插进 I2C 位时序中间，
       否则 printf 的耗时会把 SCL 拉长，反而制造出假故障。
       只在异常时打印：任一 ACK=NACK 或读出全 0；正常时串口保持干净。 */
    if ((aW | aReg | aR) != 0 || all_zero)
    {
        g_ack_event++;
        /* 100Hz 采样，异常持续时会刷屏：前 30 次每次打，之后每 200 次打一次 */
        if (g_ack_event <= 30 || (g_ack_event % 200) == 0)
            printf("[ACKDIAG] #%lu aW=%d aReg=%d aR=%d zero=%d buf0=%02X len=%d\r\n",
                   (unsigned long)g_ack_event, (int)aW, (int)aReg, (int)aR,
                   (int)all_zero, (unsigned)buf[0], (int)len);
    }
}

/**
  * @brief  读器件 ID（WHO_AM_I）
  * @retval 正常返回 0x68；读不到或接错返回 0
  */
uint8_t MPU6050_ReadID(void)
{
    uint8_t id = 0;

    MPU6050_ReadData(MPU6050_REG_WHO_AM_I, &id, 1);
    return id;
}

/**
  * @brief  初始化 MPU6050
  * @retval MPU6050_OK / MPU6050_ERR
  */
uint8_t MPU6050_Init(void)
{
    /* 上电后芯片内部要 ~100ms 稳定（数据手册 t_STARTUP）。
       这里用 DWT 忙等；调用者通常还会先 vTaskDelay 一次，双保险。 */
    Delay_ms(100);

    /* ★ 先验 ID：接错线/模块坏在这里就能发现，不用等到读数据才发现全是 0 */
    if (MPU6050_ReadID() != MPU6050_ADDR)
        return MPU6050_ERR;

    /* ① 解除睡眠。bit6 SLEEP 默认是 1，不写这句读出来永远是 0 */
    MPU6050_WriteReg(MPU6050_REG_PWR_MGMT_1, 0x00);

    /* ② 采样率分频：输出率 = 1kHz / (1 + 9) = 100Hz，
          正好等于我们的采样频率，每次读都拿到新数据，不会重复读同一个点 */
    MPU6050_WriteReg(MPU6050_REG_SMPLRT_DIV, 0x09);

    /* ③ 数字低通滤波 DLPF = 3 → 加速度 44Hz / 陀螺仪 42Hz 带宽。
          选 44Hz 的理由：走路步频 1~3Hz，峰值特征要保留；
          同时把 50Hz 工频噪声滤掉。若选 5Hz（野火取值）会把步态尖峰削平，
          计步就检测不出来了。 */
    MPU6050_WriteReg(MPU6050_REG_CONFIG, 0x03);

    /* ④ 加速度量程 ±2g（16384 LSB/g），不自检 */
    MPU6050_WriteReg(MPU6050_REG_ACCEL_CONFIG, 0x00);

    /* ⑤ 陀螺仪量程 ±2000°/s（16.4 LSB/(°/s)），不自检
          0x18 = 0b0001_1000：FS_SEL=3 */
    MPU6050_WriteReg(MPU6050_REG_GYRO_CONFIG, 0x18);

    return MPU6050_OK;
}

/**
  * @brief  一次读出 6 轴 + 温度（14 字节 burst）
  * @param  acc      加速度原始码值 [x, y, z]
  * @param  gyro     陀螺仪原始码值 [x, y, z]
  * @param  temp_raw 温度原始码值（转摄氏度：raw/340.0 + 36.53）
  */
void MPU6050_ReadAll(int16_t acc[3], int16_t gyro[3], int16_t *temp_raw)
{
    uint8_t buf[14];

    MPU6050_ReadData(MPU6050_REG_ACCEL_XOUT_H, buf, 14);

    /* 高字节在前（大端），拼成有符号 16 位 */
    acc[0]  = (int16_t)((buf[0]  << 8) | buf[1]);
    acc[1]  = (int16_t)((buf[2]  << 8) | buf[3]);
    acc[2]  = (int16_t)((buf[4]  << 8) | buf[5]);

    *temp_raw = (int16_t)((buf[6] << 8) | buf[7]);

    gyro[0] = (int16_t)((buf[8]  << 8) | buf[9]);
    gyro[1] = (int16_t)((buf[10] << 8) | buf[11]);
    gyro[2] = (int16_t)((buf[12] << 8) | buf[13]);
}
