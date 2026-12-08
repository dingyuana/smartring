/**
  ******************************************************************************
  * @file    main.c
  * @brief   STM32 智能手环实训 · 任务 5 · EXTI 中断按键（替代任务 4 的轮询）
  * @note    本章重点：中断原理、EXTI/NVIC 配置链路、ISR 设计原则。
  *          按键事件由中断即时捕获（ISR 只置标志），主循环在长延时中穿插检查标志。
  *          定时机制不变——仍是任务 2 的 delay/ 空循环，只是把 500ms 拆成 5×100ms
  *          以便插入检查点；总时长不变，不引入定时器。
  ******************************************************************************
  */
#include "stm32f10x.h"
#include "bsp_exti.h"
#include "bsp_led.h"
#include "bsp_beep.h"
#include "bsp_delay.h"

/**
  * @brief  中断与主循环之间的共享标志
  * @note   【中断重点3】必须加 volatile：
  *         ISR 异步修改这两个变量，主循环在循环里反复读。不加 volatile 时
  *         编译器可能把它们优化到寄存器里，导致主循环永远看不到 ISR 的修改。
  */
static volatile uint8_t s_key1_pressed = 0;
static volatile uint8_t s_key2_pressed = 0;

/**
  * @brief  KEY1 中断服务函数：PA0 -> EXTI0
  * @note   【中断重点4】ISR 三原则：
  *         ① 只置标志，不做耗时操作（不 Delay、不 printf、不调复杂库函数）
  *         ② 退出前必须清除挂起标志，否则会反复进入中断
  *         ③ 标志用 volatile
  *         为什么写在 main.c 而不是 stm32f10x_it.c？
  *         本模板的 it.c 没有挂进 Keil 工程，写在里面根本不会被链接。
  */
void EXTI0_IRQHandler(void)
{
    if (EXTI_GetITStatus(KEY1_INT_EXTI_LINE) != RESET)
    {
        s_key1_pressed = 1;                       /* 只置标志，立刻退出 */
        EXTI_ClearITPendingBit(KEY1_INT_EXTI_LINE); /* 清挂起位，必须做 */
    }
}

/** KEY2 中断服务函数：PC13 -> EXTI13（与 EXTI10~15 共用向量） */
void EXTI15_10_IRQHandler(void)
{
    if (EXTI_GetITStatus(KEY2_INT_EXTI_LINE) != RESET)
    {
        s_key2_pressed = 1;
        EXTI_ClearITPendingBit(KEY2_INT_EXTI_LINE);
    }
}

typedef void (*ColorFunc)(void);

/* 8 色循环表：沿用任务 3/4，作为背景任务 */
static const ColorFunc color_cycle[] =
{
    LED_RED, LED_GREEN, LED_BLUE, LED_YELLOW,
    LED_PURPLE, LED_CYAN, LED_WHITE, LED_ALL_OFF
};
#define COLOR_COUNT  ((uint8_t)(sizeof(color_cycle) / sizeof(color_cycle[0])))

#define DELAY_SLICES  5     /* 把 500ms 拆成 5 段 100ms */

int main(void)
{
    uint8_t i, slice;
    uint8_t led_show = 1;   /* LED 混色显示开关 */
    uint8_t beep_on  = 0;   /* 蜂鸣器开关 */

    EXTI_Key_Config();      /* 中断按键：替代任务 4 的 Key_GPIO_Config() */
    LED_GPIO_Config();
    BEEP_GPIO_Config();

    while (1)
    {
        for (i = 0; i < COLOR_COUNT; i++)
        {
            if (led_show)
                color_cycle[i]();
            else
                LED_ALL_OFF();

            /* 【中断重点5】把任务 4 的一整块 Delay(500ms) 拆成 5×100ms，
             * 每个小段结束就查一次标志。
             * - 总时长不变（5×100ms ≈ 500ms），没有引入定时器；
             * - 按键响应从最坏 500ms 降到最坏 100ms；
             * - 这就是「长任务要可打断」的设计思想：
             *   不是等任务全做完才响应外部事件，而是在安全点分段检查。 */
            for (slice = 0; slice < DELAY_SLICES; slice++)
            {
                Delay(DELAY_SHORT);   /* ~100ms，仍是任务 2 的空循环延时 */

                /* 中断已经把事件捕获好了，这里只负责「处理」 */
                if (s_key1_pressed)
                {
                    s_key1_pressed = 0;
                    led_show = !led_show;         /* KEY1：切换 LED 显示/熄灭 */
                }

                if (s_key2_pressed)
                {
                    s_key2_pressed = 0;
                    beep_on = !beep_on;
                    if (beep_on)
                        BEEP_On();                /* KEY2：蜂鸣器响 */
                    else
                        BEEP_Off();               /* 再按一次：停 */
                }
            }
        }
    }
}
