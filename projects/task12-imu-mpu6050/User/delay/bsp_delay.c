/**
  ******************************************************************************
  * @file    bsp_delay.c
  * @brief   DWT->CYCCNT 内核周期计数器精确延时（FreeRTOS 时代的 us 级时序方案）
  * @note    SysTick 已被 RTOS 接管做 1ms tick，vTaskDelay 最小单位 1ms；
  *          DHT11 的 40us 判位只能靠 DWT 这种不依赖中断的硬件计数器。
  *          DWT 由内核调试寄存器控制，不需要 RCC 时钟、不占标准库文件。
  ******************************************************************************
  */
#include "bsp_delay.h"

/** 72MHz 下 1us = 72 个内核周期 */
#define CYCLES_PER_US   ((uint32_t)(SystemCoreClock / 1000000UL))

/**
  * @brief  使能 DWT->CYCCNT 计数器（使用 Delay_us 前必须调用一次）
  * @note   三步走（CM3 权威指南）：
  *         ① DEMCR bit24 (TRCENA) 置 1 —— 使能 DWT 外设
  *         ② CYCCNT 清 0
  *         ③ DWT_CR bit0 (CYCCNTENA) 置 1 —— 开始计数
  */
void Delay_Init(void)
{
    DEM_CR |= DEM_CR_TRCENA;
    DWT_CYCCNT = (uint32_t)0;
    DWT_CR |= DWT_CR_CYCCNTENA;
}

/**
  * @brief  精确 us 延时（轮询 CYCCNT 差值，不依赖任何中断）
  * @param  nus 延时的微秒数
  * @note   【为什么能在 FreeRTOS 下用】它只读写内核寄存器，不碰 SysTick、
  *         不进临界区、不调任何 RTOS API——所以从 ISR 到任务都能安全调用。
  * @note   【32 位溢出】CYCCNT 约 59.6s 溢出一次（2^32/72MHz），
  *         延时一般 <1ms 不会跨溢出，但这里仍按无符号回绕正确处理。
  */
void Delay_us(uint32_t nus)
{
    uint32_t ticks = nus * CYCLES_PER_US;
    uint32_t told = DWT_CYCCNT;
    uint32_t now, elapsed = 0;

    while (elapsed < ticks)
    {
        now = DWT_CYCCNT;
        /* 无符号减法天然处理 32 位回绕：now < told 时 result 仍是正确差值 */
        elapsed += (now - told);
        told = now;
    }
}

/**
  * @brief  精确 ms 延时（给不该阻塞调度器的场合用；任务里优先用 vTaskDelay）
  */
void Delay_ms(uint32_t nms)
{
    Delay_us(nms * 1000UL);
}
