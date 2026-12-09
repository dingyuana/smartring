/** 慢走漏计诊断：逐点打印 mag/thr/state/count，看阈值何时掉 0 */
#include <stdio.h>
#include "bsp_step.h"
#define BASE 16384
#define PERIOD 75
#define AMP 4500

static int gait(int i)
{
    int half = PERIOD / 2, ph = i % PERIOD;
    return (ph < half) ? BASE + AMP * ph / half
                       : BASE + AMP * (PERIOD - ph) / (PERIOD - half);
}

int main(void)
{
    int16_t acc[3] = {0, 0, BASE};
    int i, prev_count = 0, thr_zero = 0, counted = 0;
    Step_Init();
    printf("=== slow walk diag: period=%d amp=%d ===\n", PERIOD, AMP);
    printf("idx mag   thr   state count event\n");
    for (i = 0; i < 30 * PERIOD + 60; i++) {
        int m = gait(i);
        int before_st;
        acc[2] = (int16_t)m;
        before_st = 0;
        /* 用公开接口拿不到 state，用 count 变化推断计步 */
        Step_Update(acc);
        {
            int thr = Step_GetThreshold();
            int cnt = Step_GetCount();
            if (thr == 0) thr_zero++;
            if (cnt != prev_count) { counted++; printf("  %3d %5d %5d  --   %3d  STEP\n", i, m, thr, cnt); prev_count = cnt; }
            (void)before_st;
        }
    }
    printf("total steps=%d  thr_zero_points=%d / %d\n", Step_GetCount(), thr_zero, 30 * PERIOD + 60);
    return 0;
}
