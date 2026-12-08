/**
  ******************************************************************************
  * @file    main.c
  * @brief   任务 2：蜂鸣器三声提示音（短 — 短 — 长）
  * @note    节奏：响 100ms / 停 150ms / 响 100ms / 停 150ms / 响 300ms / 停 1500ms
  *          无限循环重复。延时用空循环模块，时长为经验值。
  ******************************************************************************
  */
#include "stm32f10x.h"
#include "bsp_beep.h"
#include "bsp_delay.h"

/**
  * @brief  响一声指定时长的提示音
  * @param  dur 空循环次数（见 bsp_delay.h 的节奏宏）
  */
static void Beep_once(__IO uint32_t dur)
{
    BEEP_On();
    Delay(dur);
    BEEP_Off();
}

/**
  * @brief  播放一轮「短短长」三声
  */
static void Beep_three(void)
{
    Beep_once(DELAY_SHORT);      /* 第一声：短 */
    Delay(DELAY_GAP);

    Beep_once(DELAY_SHORT);      /* 第二声：短 */
    Delay(DELAY_GAP);

    Beep_once(DELAY_LONG);       /* 第三声：长 */
    Delay(DELAY_ROUND_END);      /* 一轮结束，停 1.5s 再开始下一轮 */
}

/* 播放轮数：3 轮 × 每轮 3 声 = 共 9 声，播完停止 */
#define BEEP_ROUNDS  3

int main(void)
{
    uint8_t i;

    BEEP_GPIO_Config();          /* PA8 推挽输出，上电默认静音 */

    for (i = 0; i < BEEP_ROUNDS; i++)
    {
        Beep_three();            /* 每轮：短 — 短 — 长 */
    }

    while (1);                   /* 三轮播完停在这里，蜂鸣器保持静音 */
}
