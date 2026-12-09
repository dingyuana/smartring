/**
  ******************************************************************************
  * @file    bsp_step.c
  * @brief   Task13 · 精准计步算法实现
  * @note    算法四步（每个采样点走一遍）：
  *          ① 算三轴合幅值 mag = |ax|+|ay|+|az|（L1 范数，不用 sqrt 浮点）
  *          ② 入 50 点滑窗，满一窗刷新动态阈值 thr = (max+min)/2
  *          ③ 峰峰值 < STEP_MIN_AMP 判静止，thr = 0 直接关闭计数
  *          ④ 状态机 IDLE → RISING → 回落确认，三道闸全过才 +1
  ******************************************************************************
  */
#include "bsp_step.h"

/* 滑动窗口：存原始三轴码值，满窗后统计幅值的最大/最小值 */
static int16_t  s_win[STEP_WIN_LEN][3];
static uint8_t  s_idx;         /* 当前写入位置 */
static uint8_t  s_filled;      /* 窗口是否填满过一轮 */

static int32_t  s_threshold;   /* 动态阈值（0 = 静止不计数） */
static int32_t  s_mag;         /* 最近一次合幅值 */
static int32_t  s_peak;        /* 当前峰的峰值 */
static uint8_t  s_state;       /* 0 = IDLE（等峰），1 = RISING（峰进行中） */
static uint16_t s_since;       /* 距上次确认步数的采样点数 */
static uint16_t s_count;       /* 累计步数 */

/**
  * @brief  计算三轴合幅值（L1 范数）
  * @note   必须用 int32 中间量：|−32768| 在 int16 里会溢出成 −32768。
  *         最大值 |x|+|y|+|z| = 3 × 32768 = 98304，int32 装得下。
  *         为什么不用 sqrt(ax²+ay²+az²)：Cortex-M3 无硬件 FPU，
  *         一次 sqrtf 要几十 us，100Hz 下白烧 CPU；而走路时
  *         L1 与矢量模的波形形状几乎一致，阈值法只关心相对大小。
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
  * @note   动态阈值的意义：手环佩戴方向、松紧、个人步态都会改变基线，
  *         固定阈值没法通用。(max+min)/2 相当于窗口内信号的中线，
  *         穿过中线即一次有效摆动。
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

    /* 静止保护：峰峰值太小说明没在走路，直接关掉计数。
       否则桌面微振动、呼吸起伏都会被算成步数。 */
    if ((max - min) < STEP_MIN_AMP)
    {
        s_threshold = 0;
        s_state     = 0;
        s_peak      = 0;
        return;
    }

    s_threshold = (max + min) / 2;
}

/**
  * @brief  初始化 / 清零算法状态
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
    s_mag       = 0;
    s_peak      = 0;
    s_state     = 0;
    s_since     = STEP_MIN_INTERVAL;   /* 允许第一个合法峰立刻计数 */
    s_count     = 0;
}

/**
  * @brief  每采到一个点调用一次，返回最新累计步数
  * @param  acc 三轴加速度原始码值
  * @note   ★ 判定必须逐点做，不能每窗做一次：0.6s 才判一次的话，
  *         一个完整的脚步峰可能整段落在窗口边界被跳过。
  *         窗口只负责「算阈值」，状态机负责「判步」。
  */
uint16_t Step_Update(int16_t acc[3])
{
    /* ① 合幅值 */
    s_mag = step_mag(acc[0], acc[1], acc[2]);

    /* ② 入窗 */
    s_win[s_idx][0] = acc[0];
    s_win[s_idx][1] = acc[1];
    s_win[s_idx][2] = acc[2];

    s_idx++;
    if (s_idx >= STEP_WIN_LEN)
    {
        s_idx    = 0;
        s_filled = 1;
    }

    /* ③ 满一窗刷新一次动态阈值 */
    if (s_filled && (s_idx == 0))
        step_analyze();

    /* 距上次计步的点数（饱和，防 uint16 溢出） */
    if (s_since < 0xFFFF)
        s_since++;

    /* ④ 静止：不计数，且把状态机复位，避免残留半个峰 */
    if (s_threshold == 0)
    {
        s_state = 0;
        s_peak  = 0;
        return s_count;
    }

    if (s_state == 0)
    {
        /* IDLE：双边迟滞的上沿。比演示版单沿更抗阈值附近的抖动 */
        if (s_mag > (s_threshold + STEP_HYST))
        {
            s_state = 1;
            s_peak  = s_mag;
        }
    }
    else
    {
        /* RISING：跟踪峰值，等信号回落到下沿才算一个完整峰 */
        if (s_mag > s_peak)
            s_peak = s_mag;

        if (s_mag < (s_threshold - STEP_HYST))
        {
            /* 三道闸：① 峰够高 ② 距上一步够久（防一次步伐重复计数）
               ③ 已经走过完整的上升-下降（由状态机保证） */
            if (((s_peak - s_threshold) >= STEP_MIN_PEAK) &&
                (s_since >= STEP_MIN_INTERVAL))
            {
                s_count++;
                s_since = 0;
            }

            s_state = 0;
            s_peak  = 0;
        }
    }

    return s_count;
}

uint16_t Step_GetCount(void)      { return s_count; }
int32_t  Step_GetMag(void)        { return s_mag; }
int32_t  Step_GetThreshold(void)  { return s_threshold; }
int32_t  Step_GetPeak(void)       { return s_peak; }

/**
  * @brief  步数清零（不重置窗口与阈值，避免重新走 0.6s 才恢复）
  */
void Step_Reset(void)
{
    s_count = 0;
    s_state = 0;
    s_peak  = 0;
    s_since = STEP_MIN_INTERVAL;
}
