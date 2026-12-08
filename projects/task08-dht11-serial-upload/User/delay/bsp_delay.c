/**
  ******************************************************************************
  * @file    bsp_delay.c
  * @brief   空循环粗略延时（反面教材，故意保留供教学对比）
  ******************************************************************************
  */
#include "bsp_delay.h"

/**
  * @brief  空循环延时
  * @note   参数带 __IO(volatile)，防止 -O2 优化把循环整个删掉。
  *         缺点：时长与优化等级、主频强相关，换编译器/换主频就得重新标定。
  */
void Delay(__IO uint32_t nCount)
{
    for (; nCount != 0; nCount--)
    {
    }
}

/**
  * @brief  us 级空循环延时（任务 7 新增）
  * @note   【标定依据 · 反汇编实测】72MHz + -O1 下 Delay_us 编译为：
  *         外层 11 cycles + 内层每轮 11 cycles × US_LOOP_COUNT。
  *         取 6 → 77 cycles ≈ 1.07us；原来取 10 → 121 cycles ≈ 1.68us（偏慢 68%），
  *         导致 DHT11 的 30us 拉高变 50us、40us 判位采样变 67us，直接读失败。
  * @note   换主频或换优化等级必须重新标定：用示波器/IO 翻转测 100us 实际时长，
  *         按比例改 US_LOOP_COUNT；不能直接照抄本数值。
  * @note   DHT11 判位窗口：0 的高电平 26~28us、1 的高电平 70us，
  *         在 40us 处采样即可区分——只要误差不超过 ±20us 就能正确读数，
  *         所以空循环这种「不精确延时」在这里够用（教学上正好对比 SysTick 的精确）。
  */
#define US_LOOP_COUNT  ((uint32_t)6)

void Delay_us(uint32_t nus)
{
    /* i 加 volatile 防 -O1/-O2 把内层空循环优化掉；
     * nus 形参不加 volatile——否则 Delay_ms(18) 里 ulong→volatile uint32 隐式转换
     * 会触发 #191-D 告警（任务 2 踩过同款坑） */
    __IO uint32_t i;

    while (nus != 0)
    {
        i = US_LOOP_COUNT;
        while (i != 0)
        {
            i--;
        }
        nus--;
    }
}
