/**
  ******************************************************************************
  * @file    bsp_systick.c
  * @brief   SysTick 10us 节拍 + 精确延时（替代空循环）
  * @note    TimingDelay 必须 volatile：它在 ISR 里递减、主循环里读，
  *          不加 volatile 编译器会把它优化进寄存器 → 主循环永远等不到 0。
  *          这是知识库卡片 kp-stm32-systick-tick 的明确警示。
  ******************************************************************************
  */
#include "bsp_systick.h"

/** 节拍计数器：ISR 里减、主循环里读 → 必须 volatile */
static __IO uint32_t s_timing_delay = 0;

/**
  * @brief  初始化 SysTick 为 10us 一次中断
  * @note   SysTick_Config() 是 CMSIS 内联函数（core_cm3.h），
  *         内部自动配 LOAD/VAL/CTRL 并把优先级设为最低——不占标准库文件。
  */
void SysTick_Init(void)
{
    if (SysTick_Config(SYSTICK_RELOAD) != 0)
    {
        while (1);   /* 装载值超 24 位，配置失败（本工程 720 不会发生） */
    }
}

/**
  * @brief  us 延时（精确，单位是真实 us）
  * @param  nus 延时的微秒数，内部按 10us 节拍向上取整
  * @note   与任务 7 DHT11 的空循环 Delay_us 接口一致——所以 bsp_dht11.c
  *         将来切换到本实现时一个字都不用改（模块化价值）。
  */
void Delay_us(uint32_t nus)
{
    s_timing_delay = (nus + SYSTICK_TICK_US - 1UL) / SYSTICK_TICK_US;
    while (s_timing_delay != 0)
    {
    }
}

/** ms 延时：转成 us 复用 */
void Delay_ms(uint32_t nms)
{
    Delay_us(nms * 1000UL);
}

/**
  * @brief  节拍递减（在 SysTick_Handler 中调用）
  * @note   只做减一，不printf、不做耗时操作——符合 ISR 三原则。
  */
void TimingDelay_Decrement(void)
{
    if (s_timing_delay != 0)
    {
        s_timing_delay--;
    }
}
