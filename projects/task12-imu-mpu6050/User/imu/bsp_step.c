/**
  ******************************************************************************
  * @file    bsp_step.c
  * @brief   Task12 · 动态阈值计步算法实现
  ******************************************************************************
  */
#include "bsp_step.h"

/* 滑动窗口：存原始三轴码值，满窗后统计幅值的最大/最小值 */
static int16_t  s_win[STEP_WIN_LEN][3];
static uint8_t  s_idx;          /* 当前写入位置 */
static uint8_t  s_filled;       /* 窗口是否已经填满过一轮 */

static int32_t  s_threshold;    /* 动态阈值（mag 单位，int32 防溢出） */
static uint8_t  s_above;        /* 上一次是否已在阈值上方（做沿检测） */
static uint16_t s_count;        /* 累计步数 */

/**
  * @brief  计算三轴合幅值（L1 范数）
  * @note   用 int32 中间量：|−32768| 在 int16 里会溢出成 −32768。
  *         最大值 |x|+|y|+|z| = 3 × 32768 = 98304，int32 装得下。
  */
static int32_t step_mag(int16_t x, int16_t y, int16_t z)
{
    int32_t ax = (x >= 0) ? (int32_t)x : -(int32_t)x;
    int32_t ay = (y >= 0) ? (int32_t)y : -(int32_t)y;
    int32_t az = (z >= 0) ? (int32_t)z : -(int32_t)z;

    return ax + ay + az;
}

/**
  * @brief  统计当前窗口，刷新动态阈值
  * @note   静止（峰峰值太小）时把阈值设 0，等于关闭计数——
  *         否则桌面微振动会被算成走路。
  */
static void step_analyze(void)
{
    int32_t mag;
    int32_t max = 0;
    int32_t min = 0x7FFFFFFF;
    uint8_t i;

    for (i = 0; i < STEP_WIN_LEN; i++)
    {
        mag = step_mag(s_win[i][0], s_win[i][1], s_win[i][2]);
        if (mag > max) max = mag;
        if (mag < min) min = mag;
    }

    if ((max - min) < STEP_MIN_AMP)
    {
        s_threshold = 0;        /* 静止：不计数 */
        s_above     = 0;
        return;
    }

    s_threshold = (max + min) / 2;
}

/**
  * @brief  初始化/清零算法状态
  */
void Step_Init(void)
{
    uint8_t i;

    for (i = 0; i < STEP_WIN_LEN; i++)
    {
        s_win[i][0] = 0;
        s_win[i][1] = 0;
        s_win[i][2] = 0;
    }

    s_idx       = 0;
    s_filled    = 0;
    s_threshold = 0;
    s_above     = 0;
    s_count     = 0;
}

/**
  * @brief  每采到一个点就调用一次，返回最新累计步数
  * @param  acc 三轴加速度原始码值
  * @retval 累计步数
  * @note   采样频率决定一切：100Hz 调用 = 每 10ms 一个点。
  *         如果改采样率，STEP_WIN_LEN 也要跟着改（保持窗口 ≈ 0.5 秒）。
  */
uint16_t Step_Update(int16_t acc[3])
{
    int32_t mag;

    /* ① 入窗 */
    s_win[s_idx][0] = acc[0];
    s_win[s_idx][1] = acc[1];
    s_win[s_idx][2] = acc[2];

    s_idx++;
    if (s_idx >= STEP_WIN_LEN)
    {
        s_idx    = 0;
        s_filled = 1;
    }

    /* ② 满一窗就刷新一次动态阈值 */
    if (s_filled && (s_idx == 0))
    {
        step_analyze();
    }

    /* ③ 逐点做过阈值沿检测（带迟滞）
         注意：这里更新的是"每个采样点"，不是"每个窗口"——
         窗口只负责算阈值，判定必须逐点做，否则 0.5 秒才判一次，
         一个完整的脚步峰可能整段被跳过。 */
    mag = step_mag(acc[0], acc[1], acc[2]);

    if (s_threshold > 0)
    {
        if (!s_above && (mag > s_threshold))
        {
            s_above = 1;
            s_count++;
        }
        else if (s_above && (mag < (s_threshold - STEP_HYST)))
        {
            s_above = 0;
        }
    }

    return s_count;
}

/**
  * @brief  读取累计步数（不更新算法）
  */
uint16_t Step_GetCount(void)
{
    return s_count;
}

/**
  * @brief  步数清零
  */
void Step_Reset(void)
{
    s_count = 0;
    s_above = 0;
}
