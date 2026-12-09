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
        /* ★ 采集期间禁止任务切换（vTaskSuspendAll），而不是关中断。
         *   原因：DHT11 判位靠 Delay_us 测高电平宽度，bit 周期只有 26~70us。
         *   GUI_Task 与本任务同为优先级 2，1ms 节拍一到就轮转，正好把 40bit
         *   时序切碎 → err=4（位超时）/ err=5（校验和错）。
         *   vTaskSuspendAll 只冻结调度器，SysTick 仍在计数、串口中断照常响应，
         *   所以 vTaskDelay 的时基不会漂，串口回显也不丢字节。
         *   代价：这一小段（约 25ms）内其它任务拿不到 CPU，2 秒一次可忽略。 */
        vTaskSuspendAll();
        msg.result = DHT11_Read_TempAndHumidity(&msg.data);
        (void)xTaskResumeAll();
        xQueueSend(g_dht_queue, &msg, 0);   /* 队列满则丢弃本次，绝不阻塞 */

        /* Task10：同一份采样转发给 GUI 任务（Uart/GUI 双消费者互不抢占） */
        {
            GuiMsg_t gui_msg;
            gui_msg.type  = 0;
            gui_msg.value = msg.result;
            gui_msg.data  = msg.data;
            xQueueSend(g_gui_queue, &gui_msg, 0);
        }

        /* ★ 非阻塞 2 秒：这段时间 CPU 去跑 LED/Beep/Key/Uart */
        vTaskDelay(DHT_SAMPLE_MS / portTICK_PERIOD_MS);
    }
}
