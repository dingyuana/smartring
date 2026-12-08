/**
  ******************************************************************************
  * @file    main.c
  * @brief   STM32 智能手环实训 · 任务 8 · DHT11 采集 + 串口上报（SysTick 精确时基版）
  * @note    本章目标：用单总线 GPIO 时序读 DHT11（PE6），每 2 秒通过 USART1 的
  *          printf 重定向把温湿度发给上位机串口助手。
  *          【本版重写点】时序延时从任务 8 初版的「空循环 Delay_us（实测漂移 68%）」
  *          换成任务 7 的 SysTick 精确时基 Delay_us()——硬件 10us 节拍，不受主频/
  *          优化等级影响，bsp_dht11.c 的时序逻辑（六步/判位/校验）一个字没改。
  *          - 保留任务 5/6/7 的 EXTI 按键 + USART1 接收中断 + SysTick 作对照
  *          - 2 秒采样节拍由 Delay_ms(100)×5×4 精确凑出，不再靠空循环估算
  ******************************************************************************
  */
#include "stm32f10x.h"
#include "bsp_usart.h"
#include "bsp_exti.h"
#include "bsp_led.h"
#include "bsp_beep.h"
#include "bsp_systick.h"
#include "bsp_dht11.h"

/* ISR 与主循环共享标志（volatile，任务 5/6 沿用） */
static volatile uint8_t s_rx_byte = 0;
static volatile uint8_t s_rx_done = 0;
static volatile uint8_t s_key1_pressed = 0;
static volatile uint8_t s_key2_pressed = 0;

/**
  * @brief  SysTick 中断服务函数：每 10us 一次，只递减节拍计数
  * @note   任务 8 新增：DHT11 的 Delay_us() 依赖本 ISR 递减 s_timing_delay。
  *         ISR 三原则——只做递减、无标志要清（硬件自动重装）、计数器已 volatile。
  *         正因 ISR 极短（<1us），DHT11 读位期间可以保留它、只屏蔽别的中断。
  */
void SysTick_Handler(void)
{
    TimingDelay_Decrement();
}

/** USART1 接收中断：只存字节 + 置标志（ISR 三原则） */
void USART1_IRQHandler(void)
{
    if (USART_GetITStatus(DEBUG_USARTx, USART_IT_RXNE) != RESET)
    {
        s_rx_byte = (uint8_t)USART_ReceiveData(DEBUG_USARTx);
        s_rx_done = 1;
    }
}

/** KEY1：PA0 -> EXTI0 */
void EXTI0_IRQHandler(void)
{
    if (EXTI_GetITStatus(KEY1_INT_EXTI_LINE) != RESET)
    {
        s_key1_pressed = 1;
        EXTI_ClearITPendingBit(KEY1_INT_EXTI_LINE);
    }
}

/** KEY2：PC13 -> EXTI13 */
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

#define DELAY_SLICES       5      /* 每种颜色拆 5×100ms = 500ms（精确） */
#define DHT11_SAMPLE_GAP   4      /* 每 4 种颜色读一次 = 4×500ms = 2 秒采样周期 */

int main(void)
{
    uint8_t i, slice;
    uint8_t led_show = 1;
    uint8_t beep_on  = 0;
    uint8_t color_ticks = 0;      /* 颜色计数，凑够 DHT11_SAMPLE_GAP 就采样 */
    uint8_t dht_ret;              /* DHT11 读取结果码（诊断用） */
    DHT11_Data_TypeDef dht11_data;

    USART1_Config();
    EXTI_Key_Config();
    LED_GPIO_Config();
    BEEP_GPIO_Config();
    DHT11_Init();

    /* ★ 本版核心：初始化 SysTick 10us 时基，DHT11 时序与采样节拍都走它 */
    SysTick_Init();

    printf("\r\n==== Task08 DHT11 -> USART1 -> PC (SysTick timing) ====\r\n");
    printf("Baud 115200 8-N-1. Sampling DHT11 every 2 seconds.\r\n");
    printf("KEY1 toggles LED, KEY2 toggles BEEP. Type a char to echo.\r\n");

    while (1)
    {
        for (i = 0; i < COLOR_COUNT; i++)
        {
            if (led_show)
                color_cycle[i]();
            else
                LED_ALL_OFF();

            /* 5×100ms = 500ms（精确硬件时基），每段插检查点保响应 */
            for (slice = 0; slice < DELAY_SLICES; slice++)
            {
                Delay_ms(100);

                /* 中断标志处理（任务 5/6 沿用） */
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

            /* 每 4 种颜色 = 2 秒，读一次 DHT11 并上报 */
            color_ticks++;
            if (color_ticks >= DHT11_SAMPLE_GAP)
            {
                color_ticks = 0;

                dht_ret = DHT11_Read_TempAndHumidity(&dht11_data);
                if (dht_ret == DHT11_OK)
                {
                    /* 可读文本格式：Temp:25C Humi:60% */
                    printf("Temp:%dC Humi:%d%%\r\n",
                           (int)dht11_data.temp_int,
                           (int)dht11_data.humi_int);
                }
                else
                {
                    /* 诊断码：1=无响应 2=低超时 3=高超时 4=读位超时 5=校验错 */
                    printf("DHT11 err=%d (1=noresp 2=low 3=high 4=bit 5=check)\r\n",
                           (int)dht_ret);
                }
            }
        }
    }
}
