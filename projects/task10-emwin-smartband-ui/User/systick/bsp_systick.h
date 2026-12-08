#ifndef __BSP_SYSTICK_H
#define __BSP_SYSTICK_H

#include "stm32f10x.h"

/**
  * @brief  SysTick 精确延时（任务 7 新增，替代任务 2 的空循环）
  * @note   【为什么需要它】空循环延时的时长随主频/优化等级漂移，任务 7 之前
  *         用 US_LOOP_COUNT=10 当 1us，反汇编实测却是 1.68us——DHT11 直接读失败。
  *         SysTick 是 CM3 内核自带的 24 位递减计数器，时钟源 = 系统时钟（72MHz），
  *         时长由硬件决定，不受编译器优化等级影响。
  * @note   【节拍为什么是 10us 不是 1us】72MHz 下 1us 中断 = 每秒 100 万次，
  *         ISR 压栈出栈开销占 15%+，还会频繁打断 USART 接收。原课程与野火例程
  *         都用 10us 节拍（720 ticks），对 LED 500ms 和 DHT11 的 40us 判位都够。
  * @note   【FreeRTOS 铺垫】FreeRTOS 接管 SysTick 作为任务调度节拍（configTICK_RATE_HZ），
  *         本任务先建立"硬件时基"概念，移植后延时函数换成 vTaskDelay 即可。
  */
#define SYSTICK_TICK_US     10UL                                    /* 每节拍 10us */
#define SYSTICK_RELOAD      (SystemCoreClock / 100000UL)            /* 72MHz → 720 ticks = 10us */

void SysTick_Init(void);
void Delay_us(uint32_t nus);
void Delay_ms(uint32_t nms);
void TimingDelay_Decrement(void);

#endif /* __BSP_SYSTICK_H */
