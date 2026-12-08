/**
  ******************************************************************************
  * @file    dht11_task.c
  * @brief   DHT11 任务：每 2 秒采一次，把结果通过队列发给 Uart_Task
  * @note    【DWT 时基】采集期间用 Delay_us()（DWT->CYCCNT）做 us 级时序；
  *          两次采集之间用 vTaskDelay(2000) 让出 CPU——DHT11 要求间隔 >1s，
  *          这 2 秒里其它 4 个任务照常跑，正是「多任务并行」的直观证据。
  ******************************************************************************
  */
#include "app_config.h"
#include "bsp_dht11.h"

#define DHT_SAMPLE_MS  2000

void DHT11_Task(void *pvParameters)
{
    DhtMsg_t msg;

    (void)pvParameters;

    while (1)
    {
        msg.result = DHT11_Read_TempAndHumidity(&msg.data);
        xQueueSend(g_dht_queue, &msg, 0);   /* 队列满则丢弃本次，绝不阻塞 */

        /* ★ 非阻塞 2 秒：这段时间 CPU 去跑 LED/Beep/Key/Uart */
        vTaskDelay(DHT_SAMPLE_MS / portTICK_PERIOD_MS);
    }
}
