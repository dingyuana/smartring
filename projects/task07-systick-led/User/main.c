/**
  ******************************************************************************
  * @file    main.c
  * @brief   STM32 智能手环实训 · 任务 7 · SysTick 精确时基控制 LED
  * @note    本章目标：用 CM3 内核 SysTick 产生 10us 精确节拍，替代任务 2 的空循环。
  *          - LED 8 色循环，每色精确 500ms（Delay_ms(500)）——对比任务 3 的空循环版；
  *          - SysTick ISR 写在 main.c（模板 stm32f10x_it.c 未挂进工程）；
  *          - 保留任务 5/6 的 EXTI 按键 + USART1 接收中断作对照。
  * @note    【重排说明】原任务 7（DHT11）因空循环时序不准已延后为任务 8。
  ******************************************************************************
  */
#include "stm32f10x.h"
#include "bsp_usart.h"
#include "bsp_exti.h"
#include "bsp_led.h"
#include "bsp_beep.h"
#include "bsp_systick.h"

/** ISR 与主循环共享标志（volatile，任务 5/6 沿用） */
static volatile uint8_t s_rx_byte = 0;
static volatile uint8_t s_rx_done = 0;
static volatile uint8_t s_key1_pressed = 0;
static volatile uint8_t s_key2_pressed = 0;

/**
  * @brief  SysTick 中断服务函数：每 10us 一次，只递减节拍计数
  * @note   【新增的中断源】这是内核外设中断，与 EXTI（外部事件）、
  *         USART1（片上外设）并列——三种中断源在本工程同场对比。
  *         ISR 三原则仍然成立：只做 s_timing_delay--，短小、无标志要清（硬件自动重装）、
  *         被访问的计数器已 volatile。
  */
void SysTick_Handler(void)
{
    TimingDelay_Decrement();
}

/** USART1 接收中断：只存字节 + 置标志（任务 6 原样保留） */
void USART1_IRQHandler(void)
{
    if (USART_GetITStatus(DEBUG_USARTx, USART_IT_RXNE) != RESET)
    {
        s_rx_byte = (uint8_t)USART_ReceiveData(DEBUG_USARTx);
        s_rx_done = 1;
    }
}

/** KEY1：PA0 -> EXTI0（任务 5 原样保留） */
void EXTI0_IRQHandler(void)
{
    if (EXTI_GetITStatus(KEY1_INT_EXTI_LINE) != RESET)
    {
        s_key1_pressed = 1;
        EXTI_ClearITPendingBit(KEY1_INT_EXTI_LINE);
    }
}

/** KEY2：PC13 -> EXTI13（任务 5 原样保留） */
void EXTI15_10_IRQHandler(void)
{
    if (EXTI_GetITStatus(KEY2_INT_EXTI_LINE) != RESET)
    {
        s_key2_pressed = 1;
        EXTI_ClearITPendingBit(KEY2_INT_EXTI_LINE);
    }
}

typedef void (*ColorFunc)(void);

static const ColorFunc color_cycle[] =
{
    LED_RED, LED_GREEN, LED_BLUE, LED_YELLOW,
    LED_PURPLE, LED_CYAN, LED_WHITE, LED_ALL_OFF
};
#define COLOR_COUNT  ((uint8_t)(sizeof(color_cycle) / sizeof(color_cycle[0])))
#define LED_HOLD_MS  500     /* 精确 500ms（任务 3 是空循环 ~500ms，会漂移） */

int main(void)
{
    uint8_t i;
    uint8_t led_show = 1;
    uint8_t beep_on  = 0;

    USART1_Config();
    EXTI_Key_Config();
    LED_GPIO_Config();
    BEEP_GPIO_Config();

    /* ★ 本任务核心：初始化 SysTick 10us 节拍，之后所有延时走硬件时基 */
    SysTick_Init();

    printf("\r\n==== Task07 SysTick precision LED ====\r\n");
    printf("10us tick from SysTick. 8 colors x 500ms exact.\r\n");
    printf("KEY1 toggles LED, KEY2 toggles BEEP, type a char to echo.\r\n");

    while (1)
    {
        for (i = 0; i < COLOR_COUNT; i++)
        {
            if (led_show)
                color_cycle[i]();
            else
                LED_ALL_OFF();

            /* 精确 500ms：不再拆 5×空循环，一次调用即可，时长由硬件决定 */
            Delay_ms(LED_HOLD_MS);

            /* 500ms 后才检查中断标志——但 SysTick 节拍在后台一直走，
             * 这正是"硬件时基 vs 阻塞空循环"的区别。 */
            if (s_rx_done)
            {
                s_rx_done = 0;
                printf("%c", s_rx_byte);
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
