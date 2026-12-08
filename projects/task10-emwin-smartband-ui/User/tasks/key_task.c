/**
  ******************************************************************************
  * @file    key_task.c
  * @brief   按键任务：阻塞等 ISR 发来的按键队列，转发控制命令
  * @note    【ISR→任务 解耦】EXTI ISR 只做 xQueueSendFromISR（短！），
  *          真正的业务逻辑（切 LED、切蜂鸣器）放到任务里做——ISR 三原则的 RTOS 版。
  *          KEY1：切 LED 显示开关（用任务通知给 LED_Task）
  *          KEY2：切蜂鸣器（发 BeepMsg_t 给 Beep_Task）
  ******************************************************************************
  */
#include "app_config.h"

/* LED 显示开关：LED_Task 读、Key_Task 写。单字节访问在 CM3 上原子，无需加锁 */
volatile uint8_t g_led_show = 1;

void Key_Task(void *pvParameters)
{
    KeyMsg_t msg;
    static uint8_t beep_on = 0;

    (void)pvParameters;

    while (1)
    {
        if (xQueueReceive(g_key_queue, &msg, portMAX_DELAY) == pdTRUE)
        {
            /* Task10：按键转发给 GUI 任务切页（Key_Task 原有逻辑不变） */
            {
                GuiMsg_t gui_msg;
                gui_msg.type  = 1;
                gui_msg.value = msg.key_code;
                xQueueSend(g_gui_queue, &gui_msg, 0);
            }

            if (msg.key_code == 1)
            {
                /* KEY1：切 LED 显示（任务通知也可，这里用全局标志最简单直观） */
                g_led_show = !g_led_show;
            }
            else if (msg.key_code == 2)
            {
                /* KEY2：切蜂鸣器，通过队列把命令转给 Beep_Task */
                BeepMsg_t bmsg;
                beep_on = !beep_on;
                bmsg.beep_on = beep_on;
                xQueueSend(g_beep_queue, &bmsg, 0);
            }
        }
    }
}
