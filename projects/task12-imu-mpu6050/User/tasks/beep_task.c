/**
  ******************************************************************************
  * @file    beep_task.c
  * @brief   蜂鸣器任务：阻塞等队列，收到 KEY2 消息才响（事件驱动）
  * @note    【队列教学点】任务不轮询按键状态，而是 xQueueReceive 阻塞等待——
  *          没消息时任务在阻塞态、不占 CPU，这是 RTOS 与裸机轮询的本质差别。
  ******************************************************************************
  */
#include "app_config.h"
#include "bsp_beep.h"

void Beep_Task(void *pvParameters)
{
    BeepMsg_t msg;

    (void)pvParameters;
    BEEP_Off();

    while (1)
    {
        /* 阻塞等消息：无消息时本任务不运行，CPU 完全让给其它任务 */
        if (xQueueReceive(g_beep_queue, &msg, portMAX_DELAY) == pdTRUE)
        {
            if (msg.beep_on)
                BEEP_On();
            else
                BEEP_Off();
        }
    }
}
