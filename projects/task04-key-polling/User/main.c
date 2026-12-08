/**
  ******************************************************************************
  * @file    main.c
  * @brief   STM32 智能手环实训 · 任务 4 · GPIO 输入（按键轮询控制 LED + 蜂鸣器）
  * @note    本章重点：GPIO 输入的配置与读取；不用中断，故意让学生体会轮询的慢。
  *          KEY1(PA0) 切换 LED 混色显示开关；KEY2(PC13) 切换蜂鸣器响/停。
  *          下面两个「慢」是刻意保留的教学设计，下一章用 EXTI 中断消除：
  *            慢点1 —— 每色 500ms 空循环阻塞，按键最长等 0.5s 才被扫描到
  *            慢点2 —— Key_Scan() 内部 while 死等释放，按住键时系统全停摆
  ******************************************************************************
  */
#include "stm32f10x.h"
#include "bsp_key.h"
#include "bsp_led.h"
#include "bsp_beep.h"
#include "bsp_delay.h"

typedef void (*ColorFunc)(void);

/* 8 色循环表：沿用任务 3，作为「背景任务」持续运行 */
static const ColorFunc color_cycle[] =
{
    LED_RED,
    LED_GREEN,
    LED_BLUE,
    LED_YELLOW,
    LED_PURPLE,
    LED_CYAN,
    LED_WHITE,
    LED_ALL_OFF
};

#define COLOR_COUNT  ((uint8_t)(sizeof(color_cycle) / sizeof(color_cycle[0])))

int main(void)
{
    uint8_t i;
    uint8_t led_show  = 1;    /* LED 混色显示开关：1=显示，0=全灭 */
    uint8_t beep_on   = 0;    /* 蜂鸣器开关：1=响，0=停 */

    Key_GPIO_Config();        /* PA0 / PC13 浮空输入 —— 本章主角 */
    LED_GPIO_Config();        /* PB0 / PB1 / PB5 推挽输出 */
    BEEP_GPIO_Config();       /* PA8 推挽输出，上电静音 */

    while (1)
    {
        for (i = 0; i < COLOR_COUNT; i++)
        {
            if (led_show)
                color_cycle[i]();     /* 背景任务：当前颜色亮起 */
            else
                LED_ALL_OFF();        /* KEY1 关掉后保持全灭 */

            Delay(DELAY_COLOR);       /* 慢点1：500ms 空循环，CPU 全程被占住 */

            /* 慢点1 的直接后果：只有等这 500ms 走完，程序才执行到下面两行扫描。
             * 按键事件可能在任意时刻发生，但最坏要等 500ms 才被"看见"。 */
            if (Key_Scan(KEY1_GPIO_PORT, KEY1_GPIO_PIN) == KEY_ON)
            {
                led_show = !led_show; /* KEY1：切换 LED 显示/熄灭 */
            }

            /* 慢点2：Key_Scan 内部死等释放。
             * 按住 KEY2 不放时 CPU 卡在 while 里，LED 停止换色、
             * 连 KEY1 也不会被扫描 —— 单线程轮询的硬伤。 */
            if (Key_Scan(KEY2_GPIO_PORT, KEY2_GPIO_PIN) == KEY_ON)
            {
                beep_on = !beep_on;
                if (beep_on)
                    BEEP_On();        /* KEY2：蜂鸣器响 */
                else
                    BEEP_Off();       /* 再按一次：停 */
            }
        }
    }
}
