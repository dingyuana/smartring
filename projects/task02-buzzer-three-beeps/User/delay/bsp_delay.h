#ifndef __BSP_DELAY_H
#define __BSP_DELAY_H

#include "stm32f10x.h"

/**
  * @brief  空循环粗略延时
  * @note   【教学提醒】时长随编译优化等级、主频变化，只能「大概」，
  *         不能当精确时基用。本任务用它做蜂鸣器节奏，是故意的：
  *         让学生亲眼看到「响多少毫秒」不靠谱，为后续 SysTick/FreRTOS 精确延时铺垫。
  * @param  nCount 循环次数，经验换算：72MHz/-O2 下 1ms ≈ 0xC0000 次
  */
void Delay(__IO uint32_t nCount);

/* 节奏参数（经验值，需按实际主频/优化等级实测校准） */
#define DELAY_SHORT     ((uint32_t)0x0C0000)   /* 短声 ~100ms */
#define DELAY_GAP       ((uint32_t)0x120000)   /* 声间隔 ~150ms */
#define DELAY_LONG      ((uint32_t)0x240000)   /* 长声 ~300ms */
#define DELAY_ROUND_END ((uint32_t)0xB40000)   /* 一轮结束停 ~1500ms */

#endif /* __BSP_DELAY_H */
