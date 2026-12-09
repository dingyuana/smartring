/**
  ******************************************************************************
  * @file    uart_task.c
  * @brief   UART 任务：阻塞等 DHT11 数据队列，打印上报；回显由 ISR 直接完成
  * @note    【互斥量教学点】printf 是全局共享资源——多个任务同时 printf 会把字符
  *          交错输出（"TemAtp:..." 这种串味）。用 mutex 包住整条打印，保证原子性。
  *          ISR 里绝不 printf（阻塞等 TXE 会让 ISR 变长），回显靠 ISR 直接发字节。
  ******************************************************************************
  */
#include "app_config.h"
#include "bsp_usart.h"

void Uart_Task(void *pvParameters)
{
    DhtMsg_t msg;

    (void)pvParameters;

    while (1)
    {
        if (xQueueReceive(g_dht_queue, &msg, portMAX_DELAY) == pdTRUE)
        {
            /* ★ 互斥量保护：拿不到锁就最多等 100 tick，不无限阻塞 */
            if (xSemaphoreTake(g_printf_mutex, 100) == pdTRUE)
            {
                if (msg.result == DHT11_OK)
                    printf("Temp:%dC Humi:%d%%\r\n",
                           (int)msg.data.temp_int, (int)msg.data.humi_int);
                else
                    printf("DHT11 err=%d\r\n", (int)msg.result);

                xSemaphoreGive(g_printf_mutex);
            }
        }
    }
}
