/**
  ******************************************************************************
  * @file    bsp_mpu6050.h
  * @brief   Task12 · MPU6050 六轴传感器驱动
  * @note    【芯片是什么】
  *          InvenSense MPU6050 = 3 轴加速度计 + 3 轴陀螺仪 + 数字温度传感器，
  *          内置 16 位 ADC，通过 I2C 输出原始码值，自带 DMP 运动处理器。
  *          本任务只读原始数据（不做 DMP 姿态解算），把姿态融合留作扩展。
  *
  *          【量程与换算】（本工程配置）
  *            加速度 ±2g   → 16384 LSB/g
  *            陀螺仪 ±2000°/s → 16.4 LSB/(°/s)
  *            温度   → temp_c = raw / 340.0 + 36.53
  *          ★ 量程越小分辨率越高，但超过量程会削顶（读成 ±32767）。
  *            走路 ±2g 够用；跑步建议改 ±4g（见 MPU6050_ACC_LSB_PER_G 注释）。
  ******************************************************************************
  */
#ifndef __BSP_MPU6050_H
#define __BSP_MPU6050_H

#include "stm32f10x.h"
#include "bsp_i2c.h"

/* ---- 7 位从机地址：AD0 接 GND 时 0x68，接 VCC 时 0x69 ---- */
#define MPU6050_ADDR            0x68

/* ---- 寄存器地址（只列本任务用到的） ---- */
#define MPU6050_REG_SMPLRT_DIV      0x19    /* 采样率分频 */
#define MPU6050_REG_CONFIG          0x1A    /* 数字低通滤波 DLPF */
#define MPU6050_REG_GYRO_CONFIG     0x1B    /* 陀螺仪量程 */
#define MPU6050_REG_ACCEL_CONFIG    0x1C    /* 加速度量程 */
#define MPU6050_REG_ACCEL_XOUT_H    0x3B    /* 加速度 X 高字节，后面 5 字节连排 */
#define MPU6050_REG_TEMP_OUT_H      0x41    /* 温度高字节 */
#define MPU6050_REG_GYRO_XOUT_H     0x43    /* 陀螺仪 X 高字节，后面 5 字节连排 */
#define MPU6050_REG_PWR_MGMT_1      0x6B    /* 电源管理 1：bit6=SLEEP */
#define MPU6050_REG_WHO_AM_I        0x75    /* 器件 ID，固定 0x68 */

/* ---- 量程换算系数 ---- */
#define MPU6050_ACC_LSB_PER_G       16384.0f   /* ±2g  */
#define MPU6050_GYRO_LSB_PER_DPS    16.4f      /* ±2000°/s */

/* ---- 初始化返回值 ---- */
#define MPU6050_OK                  1
#define MPU6050_ERR                 0

void    MPU6050_WriteReg(uint8_t reg, uint8_t val);
void    MPU6050_ReadData(uint8_t reg, uint8_t *buf, uint16_t len);
uint8_t MPU6050_ReadID(void);
uint8_t MPU6050_Init(void);
void    MPU6050_ReadAll(int16_t acc[3], int16_t gyro[3], int16_t *temp_raw);

/* ---- ACKDIAG 诊断版：最近一次 burst 读的 ACK 状态（0=应答 1=无应答）----
       imu_task 每秒打印，用来判断"读出全 0"是否伴随 I2C 无应答 */
extern uint8_t  g_ack_last_aW, g_ack_last_aReg, g_ack_last_aR, g_ack_last_zero;
extern uint32_t g_ack_event;

#endif /* __BSP_MPU6050_H */
