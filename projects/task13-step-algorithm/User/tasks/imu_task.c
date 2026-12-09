/**
  ******************************************************************************
  * @file    imu_task.c
  * @brief   Task13 · MPU6050 采集 + 精准计步（100Hz 采样 + 标定输出）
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
  *          计步算法按"点数"算窗口，采样率一漂窗口时长就变了，
  *          所以这里必须用 Until 版本。
  ******************************************************************************
  */
#include "app_config.h"
#include "bsp_mpu6050.h"
#include "bsp_step.h"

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

    (void)pvParameters;

    /* 上电先等 MPU6050 内部起振（数据手册 t_STARTUP 约 100ms） */
    vTaskDelay(pdMS_TO_TICKS(150));

    if (MPU6050_Init() != MPU6050_OK)
    {
        /* ★ 失败也要给界面一个交代，否则屏幕上运动页永远是 0，
             用户分不清"没在动"还是"传感器没接" */
        msg.ok       = 0;
        msg.steps    = 0;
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

    Step_Init();

    period    = pdMS_TO_TICKS(IMU_PERIOD_MS);
    last_wake = xTaskGetTickCount();

    while (1)
    {
        /* ① 一次 burst 读出 14 字节：加速度 + 温度 + 陀螺仪 */
        MPU6050_ReadAll(acc, gyro, &temp_raw);

        /* ② 喂给计步算法（每个采样点都喂，算法自己维护窗口） */
        msg.steps = Step_Update(acc);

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

        /* ④ 每 1 秒串口上报一次（mag/thr 供参数实测标定看曲线）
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
                printf("IMU acc=(%6d,%6d,%6d) gyro=(%5d,%5d,%5d) t=%d.%dC mag=%ld thr=%ld peak=%ld step=%u\r\n",
                       (int)acc[0], (int)acc[1], (int)acc[2],
                       (int)gyro[0], (int)gyro[1], (int)gyro[2],
                       ti, tf, (long)Step_GetMag(), (long)Step_GetThreshold(), (long)Step_GetPeak(), (unsigned)msg.steps);
                xSemaphoreGive(g_printf_mutex);
            }
        }

        n++;
        vTaskDelayUntil(&last_wake, period);
    }
}
