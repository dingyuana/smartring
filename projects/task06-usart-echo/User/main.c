/**
  ******************************************************************************
  * @file    main.c
  * @brief   STM32 智能手环实训 · 任务 6 · USART1 串口中断回显（中断机制复现）
  * @note    本章目标：换一个中断源（片上外设 USART1 收到字节），再次走一遍任务 5
  *          学过的「中断六步链路」，验证 ISR 三原则仍然成立。
  *          - 按键 EXTI 中断保留，作为对照；
  *          - 串口 ISR 只存字节 + 置标志，主循环回显（阻塞式发送）；
  *          - printf 重定向到 USART1，开机打印提示。
  *          定时机制不变——仍是任务 2 的空循环延时，500ms 拆 5×100ms 插检查点。
  ******************************************************************************
  */
#include "stm32f10x.h"
#include "bsp_usart.h"
#include "bsp_exti.h"
#include "bsp_led.h"
#include "bsp_beep.h"
#include "bsp_delay.h"

/**
  * @brief  ISR 与主循环之间的共享标志
  * @note   【中断三原则 · volatile】串口字节在 ISR 里异步写入，主循环反复读。
  *         不加 volatile，编译器可能把 s_rx_done 优化进寄存器，主循环永远看不到更新。
  */
static volatile uint8_t s_rx_byte = 0;
static volatile uint8_t s_rx_done = 0;

/* 任务 5 的两个按键标志（保留作对照：外部中断 vs 片上外设中断） */
static volatile uint8_t s_key1_pressed = 0;
static volatile uint8_t s_key2_pressed = 0;

/**
  * @brief  USART1 中断服务函数：收到一个字节 → RXNE 置位 → 进 ISR
  * @note   【中断三原则复现】
  *         ① 短小：只存字节 + 置标志，绝不 printf / Delay
  *         ② 清标志：USART_ReceiveData() 读 DR 的动作本身会硬件清 RXNE——
  *            这是与 EXTI 的关键差异！EXTI 要显式调 ClearITPendingBit()，
  *            USART 的 RXNE 靠「读数据寄存器」自动清，不读就出不来下一次中断。
  *         ③ volatile：两个共享变量都已声明 volatile。
  *         函数名必须叫 USART1_IRQHandler —— 与启动文件向量表里的名字完全一致。
  */
void USART1_IRQHandler(void)
{
    if (USART_GetITStatus(DEBUG_USARTx, USART_IT_RXNE) != RESET)
    {
        s_rx_byte = (uint8_t)USART_ReceiveData(DEBUG_USARTx);  /* 读 DR，自动清 RXNE */
        s_rx_done = 1;
    }
}

/** KEY1 中断服务函数：PA0 -> EXTI0（任务 5 原样保留） */
void EXTI0_IRQHandler(void)
{
    if (EXTI_GetITStatus(KEY1_INT_EXTI_LINE) != RESET)
    {
        s_key1_pressed = 1;
        EXTI_ClearITPendingBit(KEY1_INT_EXTI_LINE);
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

/* 8 色循环表：沿用任务 3/4/5，作为背景任务 */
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

    USART1_Config();        /* 串口中断：本任务新增 */
    EXTI_Key_Config();      /* 按键中断：任务 5 保留，作对照 */
    LED_GPIO_Config();
    BEEP_GPIO_Config();

    /* printf 已重定向到 USART1：开机提示（波特率 115200 8-N-1） */
    printf("\r\n==== Task06 USART1 RXNE interrupt echo ====\r\n");
    printf("Baud 115200 8-N-1. Type a char, MCU echoes it back.\r\n");
    printf("KEY1 toggles LED, KEY2 toggles BEEP (task5 kept).\r\n");

    while (1)
    {
        for (i = 0; i < COLOR_COUNT; i++)
        {
            if (led_show)
                color_cycle[i]();
            else
                LED_ALL_OFF();

            /* Interrupt checkpoint：仍是任务 2 的空循环，5×100ms=500ms 总时长不变 */
            for (slice = 0; slice < DELAY_SLICES; slice++)
            {
                Delay(DELAY_SHORT);   /* ~100ms */

                /* 【本任务核心】中断只管置标志，回显在主循环做。
                 * 用 printf("%c") 走重定向通道原样发回收到的字节——
                 * 若把 printf 挪进 ISR，TXE 等待会把 ISR 拖长，违背三原则。 */
                if (s_rx_done)
                {
                    s_rx_done = 0;
                    printf("%c", s_rx_byte);      /* 字符回显 */
                }

                if (s_key1_pressed)
                {
                    s_key1_pressed = 0;
                    led_show = !led_show;
                }

                if (s_key2_pressed)
                {
                    s_key2_pressed = 0;
                    beep_on = !beep_on;
                    if (beep_on)
                        BEEP_On();
                    else
                        BEEP_Off();
                }
            }
        }
    }
}
