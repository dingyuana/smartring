/**
  ******************************************************************************
  * @file    imu_task.c
  * @brief   Task12 · MPU6050 采集任务（100Hz 采样 + 6 轴原始数据上屏）
  * @note    【三种输出节奏，各走各的通道】
  *            · 采样：100Hz（10ms 一次），跑在任务里，最费 CPU 的一环；
  *            · 送 GUI：200ms 一次（每 20 个采样点），因为屏幕本来就 200ms 一帧，
  *              发再快也只是被覆盖——这样队列永远不溢出；
  *            · 串口上报：1 秒一次，给上位机/示波器看趋势，太快会刷屏。
  *
  *          【为什么用 vTaskDelayUntil 而不是 vTaskDelay】
  *          vTaskDelay(10) 的实际周期 = 10ms + 本次循环的执行时间，
  *          累积下来采样率会明显低于 100Hz（读一次 I2C 要 1ms 左右）。
  *          vTaskDelayUntil 是"绝对时刻"唤醒：以固定节拍为基准，
  *          执行时间被自动扣掉，周期稳定在 10.000ms。
  *          稳定的 100Hz 节拍是下一章计步算法的基础（任务 13）——
  *          算法按"点数"算窗口，采样率一漂窗口时长就变了。
  ******************************************************************************
  */
#include "app_config.h"
#include "bsp_mpu6050.h"

#define IMU_PERIOD_MS      10     /* 采样周期 10ms = 100Hz */
#define IMU_TO_GUI_DIV     20     /* 每 20 点（200ms）送一次界面 */
#define IMU_TO_LOG_DIV     100    /* 每 100 点（1s）串口上报一次 */

void IMU_Task(void *pvParameters)
{
    int16_t   acc[3] = {0};
    int16_t   gyro[3] = {0};
    int16_t   temp_raw = 0;
    ImuMsg_t  msg;
    TickType_t     last_wake;
    TickType_t     period;
    uint16_t  n = 0;
    int32_t   t10;
    int       ti, tf;
    uint16_t  zero_cnt = 0;       /* 连续全0计数（100Hz，20 次 = 200ms） */
    uint32_t  recovery_cnt = 0;   /* 重新初始化（唤醒）次数 */

    (void)pvParameters;

    /* 上电先等 MPU6050 内部起振（数据手册 t_STARTUP 约 100ms） */
    vTaskDelay(pdMS_TO_TICKS(150));

    if (MPU6050_Init() != MPU6050_OK)
    {
        /* ★ 失败也要给界面一个交代，否则屏幕上运动页永远是 0，
             用户分不清"没在动"还是"传感器没接" */
        msg.ok       = 0;
        msg.temp_raw = 0;
        msg.acc[0] = msg.acc[1] = msg.acc[2] = 0;
        msg.gyro[0] = msg.gyro[1] = msg.gyro[2] = 0;
        xQueueSend(g_imu_queue, &msg, 0);

        if (xSemaphoreTake(g_printf_mutex, 200) == pdTRUE)
        {
            printf("[IMU] MPU6050 NOT FOUND: WHO_AM_I=0x%02X (expect 0x68)\r\n",
                   (unsigned)MPU6050_ReadID());
            printf("[IMU] Check VCC/GND, AD0(0x68 vs 0x69), PB6=SCL PB7=SDA\r\n");
            xSemaphoreGive(g_printf_mutex);
        }

        /* 永久挂起：不占 CPU、不刷屏。想复查接线就复位重来 */
        while (1)
            vTaskDelay(portMAX_DELAY);
    }

    if (xSemaphoreTake(g_printf_mutex, 200) == pdTRUE)
    {
        printf("[IMU] MPU6050 ready: acc +-2g, gyro +-2000dps, sample 100Hz\r\n");
        xSemaphoreGive(g_printf_mutex);
    }

    period    = pdMS_TO_TICKS(IMU_PERIOD_MS);
    last_wake = xTaskGetTickCount();

    while (1)
    {
        /* ① 一次 burst 读出 14 字节：加速度 + 温度 + 陀螺仪 */
        MPU6050_ReadAll(acc, gyro, &temp_raw);

        /* ★ 掉电复位自愈：MPU6050 若被供电瞬态打复位，会默认进 SLEEP，
           I2C 仍应答但 14 字节全 0（ACK:0/0/0 zero:1，实测已证实）。
           连续 20 次（200ms）全 0 就重新 Init 唤醒芯片。
           ★ 不以假数据覆盖：读到的 0 照常打包送界面（见步骤②），
             显示的始终是真实读数；Init 只是把睡着的芯片叫醒。 */
        if (g_ack_last_zero)
        {
            if (zero_cnt < 20)
                zero_cnt++;
            if (zero_cnt >= 20)
            {
                uint8_t rst = MPU6050_Init();   /* 重写 PWR_MGMT_1=0 等 5 个寄存器 */
                zero_cnt = 0;                   /* 无论成败都重新计时，失败下轮再试 */
                if (xSemaphoreTake(g_printf_mutex, 100) == pdTRUE)
                {
                    printf("[IMU] recovery #%lu: re-init %s (WHO_AM_I=0x%02X)\r\n",
                           (unsigned long)++recovery_cnt,
                           (rst == MPU6050_OK) ? "OK" : "FAIL",
                           (unsigned)MPU6050_ReadID());
                    xSemaphoreGive(g_printf_mutex);
                }
            }
        }
        else
        {
            zero_cnt = 0;   /* 读到有效数据，清零连续计数 */
        }

        /* ② 直接把 6 轴原始码值打包送界面 */
        msg.acc[0]  = acc[0];
        msg.acc[1]  = acc[1];
        msg.acc[2]  = acc[2];
        msg.gyro[0] = gyro[0];
        msg.gyro[1] = gyro[1];
        msg.gyro[2] = gyro[2];
        msg.temp_raw = temp_raw;
        msg.ok       = 1;

        /* ③ 每 200ms 送一次 GUI（队列满就丢弃，绝不阻塞采样） */
        if ((n % IMU_TO_GUI_DIV) == 0)
        {
            xQueueSend(g_imu_queue, &msg, 0);
        }

        /* ④ 每 1 秒串口上报一次
              温度换算是纯整数：t10 = raw*10/340 + 365（单位 0.1℃），
              不用 %f 浮点，省 Flash 也避免 microlib 配置问题。 */
        if ((n % IMU_TO_LOG_DIV) == 0)
        {
            t10 = ((int32_t)temp_raw * 10) / 340 + 365;
            ti  = t10 / 10;
            tf  = t10 % 10;
            if (tf < 0) tf = -tf;

            if (xSemaphoreTake(g_printf_mutex, 50) == pdTRUE)
            {
                printf("IMU acc=(%6d,%6d,%6d) gyro=(%5d,%5d,%5d) t=%d.%dC "
                       "ACK:%d/%d/%d zero:%d evt:%lu\r\n",
                       (int)acc[0], (int)acc[1], (int)acc[2],
                       (int)gyro[0], (int)gyro[1], (int)gyro[2],
                       ti, tf,
                       (int)g_ack_last_aW, (int)g_ack_last_aReg, (int)g_ack_last_aR,
                       (int)g_ack_last_zero, (unsigned long)g_ack_event);
                xSemaphoreGive(g_printf_mutex);
            }
        }

        n++;
        vTaskDelayUntil(&last_wake, period);
    }
}
