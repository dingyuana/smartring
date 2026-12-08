/**
  ******************************************************************************
  * @file    main.c
  * @brief   STM32 智能手环实训 · 任务 3 · RGB 三色 LED 混色循环
  * @note    不用定时器，沿用任务 2 的 delay/ 空循环模块；
  *          应用层只做编排：点颜色 → 延时 → 下一色，一直循环。
  ******************************************************************************
  */
#include "stm32f10x.h"
#include "bsp_led.h"
#include "bsp_delay.h"

/**
  * @brief  8 色循环表：红→绿→蓝→黄→紫→青→白→灭
  * @note   用函数指针数组把「颜色序列」和「执行流程」解耦：
  *         想改顺序/增减颜色，只动这张表，主循环一行不改。
  */
typedef void (*ColorFunc)(void);

static const ColorFunc color_cycle[] =
{
    LED_RED,      /* 红 */
    LED_GREEN,    /* 绿 */
    LED_BLUE,     /* 蓝 */
    LED_YELLOW,   /* 黄 = 红 + 绿 */
    LED_PURPLE,   /* 紫 = 红 + 蓝 */
    LED_CYAN,     /* 青 = 绿 + 蓝 */
    LED_WHITE,    /* 白 = 红 + 绿 + 蓝 */
    LED_ALL_OFF   /* 全灭，一轮结束 */
};

#define COLOR_COUNT  ((uint8_t)(sizeof(color_cycle) / sizeof(color_cycle[0])))

int main(void)
{
    uint8_t i;

    LED_GPIO_Config();          /* PB0/PB1/PB5 推挽输出，上电全灭 */

    while (1)
    {
        for (i = 0; i < COLOR_COUNT; i++)
        {
            color_cycle[i]();   /* 点亮当前颜色（混色宏一次设置三路电平） */
            Delay(DELAY_COLOR); /* 保持约 500ms，用空循环，不用定时器 */
        }
        /* 一轮 8 色走完，自动从红色重新开始，一直循环 */
    }
}
