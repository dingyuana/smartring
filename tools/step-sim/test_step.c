/**
 * task13 计步算法 · PC 离线验证
 * 直接链接工程真实的 bsp_step.c，喂模拟步态的 L1 合幅值，
 * 验证：静止不误计 / 常速慢走快走计数准确 / 微振动不误计 / 超快被最小间隔拦。
 */
#include <stdio.h>
#include "bsp_step.h"

#define BASE  16384    /* 静止基线：Z 轴 1g，L1=|0|+|0|+|-16384| */

/* 三角波步态：一个周期 = 一步，峰在半周期，幅度 amp */
static int gait_mag(int i, int period, int amp)
{
    int half = period / 2;
    int ph = i % period;
    if (ph < half)
        return BASE + amp * ph / half;
    return BASE + amp * (period - ph) / (period - half);
}

/* 把合幅值装成三轴（全塞 Z 轴，L1 结果等价） */
static void feed(int mag, int16_t acc[3])
{
    acc[0] = 0;
    acc[1] = 0;
    acc[2] = (int16_t)(mag > 32767 ? 32767 : (mag < -32768 ? -32768 : mag));
}

static void run_case(const char *name, int points, int period, int amp, int expect)
{
    int16_t acc[3] = {0, 0, BASE};
    int i;
    long mn = 0x7FFFFFFF, mx = 0;

    Step_Init();
    if (period <= 0) {   /* 静止场景：恒定基线 */
        for (i = 0; i < points; i++) {
            feed(BASE, acc);
            Step_Update(acc);
        }
    } else {
        for (i = 0; i < points; i++) {
            int m = gait_mag(i, period, amp);
            if (m < mn) mn = m;
            if (m > mx) mx = m;
            feed(m, acc);
            Step_Update(acc);
        }
    }
    printf("  %-26s expect=%-4d got=%-4d  mag[%ld..%ld]\n",
           name, expect, Step_GetCount(), mn == 0x7FFFFFFF ? (long)BASE : mn,
           mx == 0 ? (long)BASE : mx);
}

int main(void)
{
    printf("=== Task13 step algorithm offline verification (100Hz) ===\n");
    printf("WIN=%d MIN_AMP=%d HYST=%d MIN_PEAK=%d MIN_INTERVAL=%d\n\n",
           STEP_WIN_LEN, STEP_MIN_AMP, STEP_HYST, STEP_MIN_PEAK, STEP_MIN_INTERVAL);

    /* 静止 10 秒：稳态基线无峰，应 0 步 */
    run_case("idle 10s", 1000, 0, 0, 0);

    /* 桌面微振动：幅度 1000 < MIN_AMP 3000，静止保护应挡住 */
    run_case("micro vibration 10s", 1000, 20, 1000, 0);

    /* 常速走 50 步：每步 0.55s(55点)，幅度 5000 */
    run_case("normal 50 steps @55pt", 50 * 55 + 60, 55, 5000, 50);

    /* 慢走 30 步：每步 0.75s(75点)，幅度 4500 */
    run_case("slow 30 steps @75pt", 30 * 75 + 60, 75, 4500, 30);

    /* 快走 60 步：每步 0.35s(35点)，幅度 5500 */
    run_case("fast 60 steps @35pt", 60 * 35 + 60, 35, 5500, 60);

    /* 超快 300步/分：每步 20点 < MIN_INTERVAL 30，最小间隔限频到约一半(50)，
       这是设计行为不是 bug——把上限锁在 200步/分附近 */
    run_case("too fast @20pt (rate limiter)", 100 * 20 + 60, 20, 5000, 50);

    return 0;
}
