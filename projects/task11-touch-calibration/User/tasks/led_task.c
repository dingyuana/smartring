/**
  ******************************************************************************
  * @file    led_task.c
  * @brief   LED 任务：8 色循环，每色 500ms（vTaskDelay 非阻塞）
  * @note    【多任务核心对比】裸机版用 Delay_ms(500) 空转 500ms，期间别的任务全停；
  *          本任务用 vTaskDelay(500)，自己进阻塞态、CPU 立刻去跑 Beep/Key/Uart/DHT11。
  ******************************************************************************
  */
#include "app_config.h"
#include "bsp_led.h"

/* KEY1 控制的 LED 显示开关（Key_Task 写，本任务读） */
extern volatile uint8_t g_led_show;

typedef void (*ColorFunc)(void);
static const ColorFunc color_cycle[] =
{
    LED_RED, LED_GREEN, LED_BLUE, LED_YELLOW,
    LED_PURPLE, LED_CYAN, LED_WHITE, LED_ALL_OFF
};
#define COLOR_COUNT  ((uint8_t)(sizeof(color_cycle) / sizeof(color_cycle[0])))
#define LED_HOLD_MS  500

void LED_Task(void *pvParameters)
{
    uint8_t i = 0;

    (void)pvParameters;

    while (1)
    {
        if (g_led_show)
            color_cycle[i]();
        else
            LED_ALL_OFF();
        i = (i + 1) % COLOR_COUNT;

        /* ★ 非阻塞延时：本任务挂起 500ms，调度器去执行其它就绪任务 */
        vTaskDelay(LED_HOLD_MS / portTICK_PERIOD_MS);
    }
}
