#ifndef __BSP_DELAY_H
#define __BSP_DELAY_H

#include "stm32f10x.h"

/**
  * @brief  DWT->CYCCNT 精确延时（任务 9 新增，FreeRTOS 时代专用）
  * @note   【为什么换掉 SysTick 版】vTaskStartScheduler() 接管 SysTick 当系统节拍
  *         （configTICK_RATE_HZ=1000 → 1ms），应用再调 SysTick_Init() 会破坏调度；
  *         而 vTaskDelay() 最小 1ms，做不了 DHT11 的 40us 判位。
  *         DWT(Data Watchpoint & Trace) 是 CM3 内核调试组件的 32 位周期计数器
  *         CYCCNT：72MHz 下每 cycle≈13.9ns，不依赖任何中断、不受 RTOS 调度影响。
  * @note   【接口稳定】Delay_us/Delay_ms 签名与任务 7/8 完全一致——
  *         bsp_dht11.c 时序代码零改动，只把 include 换回来即可。
  */
#define DWT_CR        (*(__IO uint32_t *)0xE0001000)   /* DWT 控制寄存器 */
#define DWT_CYCCNT    (*(__IO uint32_t *)0xE0001004)   /* 32 位周期计数器 */
#define DEM_CR        (*(__IO uint32_t *)0xE000EDFC)   /* 内核调试异常控制寄存器 */

#define DEM_CR_TRCENA        ((uint32_t)1 << 24)        /* DEMCR bit24: 使能 DWT */
#define DWT_CR_CYCCNTENA     ((uint32_t)1 << 0)         /* DWT_CR bit0: 使能 CYCCNT */

void Delay_Init(void);
void Delay_us(uint32_t nus);
void Delay_ms(uint32_t nms);

#endif /* __BSP_DELAY_H */
