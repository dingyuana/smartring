#ifndef __BSP_DELAY_H
#define __BSP_DELAY_H

#include "stm32f10x.h"

/**
  * @brief  空循环粗略延时
  * @note   【教学提醒】时长随编译优化等级、主频变化，只能「大概」，
  *         不能当精确时基用。任务 2 用它做蜂鸣器节奏、任务 3 用它做 LED 换色，
  *         都是故意的：让学生亲眼看到「多少毫秒」不靠谱，
  *         为后续 SysTick/FreeRTOS 精确延时铺垫。
  * @note   本模块从任务 2 原封不动复用，任务 3 只新增一个 DELAY_COLOR 宏——
  *         这就是模块化的回报：延时换场景，调用方蜂鸣器/LED 代码互不影响。
  * @param  nCount 循环次数，经验换算：72MHz/-O2 下 100ms ≈ 0xC0000 次
  */
void Delay(__IO uint32_t nCount);

/* 节奏参数（经验值，需按实际主频/优化等级实测校准） */
#define DELAY_SHORT     ((uint32_t)0x0C0000)   /* 短声 ~100ms */
#define DELAY_GAP       ((uint32_t)0x120000)   /* 声间隔 ~150ms */
#define DELAY_LONG      ((uint32_t)0x240000)   /* 长声 ~300ms */
#define DELAY_ROUND_END ((uint32_t)0xB40000)   /* 一轮结束停 ~1500ms */
#define DELAY_COLOR     ((uint32_t)0x3C0000)   /* 任务3新增：每种颜色 ~500ms（= 5×短声） */

/**
  * @brief  us 级空循环延时（任务 7 新增，供 DHT11 单总线时序用）
  * @note   【教学核心】仍是空循环，没有引入 SysTick/定时器，守住「课程还没讲定时器」的约束。
  *         代价：精度依赖 72MHz + 当前 -O1 优化等级；换主频/换优化等级必须重新标定。
  *         DHT11 判位窗口较宽（0=26~28us、1=70us，采样点 40us），容差足够，实测可通。
  */
void Delay_us(uint32_t nus);

/** ms 延时复用 us 版本，避免再写一套空循环 */
#define Delay_ms(x)  Delay_us((uint32_t)(1000UL * (x)))

#endif /* __BSP_DELAY_H */
