/**
  ******************************************************************************
  * @file    bsp_touch.c
  * @brief   触摸输入层：AD -> 屏幕坐标映射、两点校准、FLASH 掉电保存
  * @note    【为什么必须校准】
  *          电阻屏输出的是两个通道的电压（12bit AD，约 300~3900），它和屏幕
  *          像素坐标之间只是"大致线性"，每块屏的偏差还不一样（面板贴装公差）。
  *          固定公式算出来的点会整体偏移或镜像，必须用两个已知点把线性关系
  *          现场测出来，这就是两点校准。
  *
  *          【两点定线性】
  *          设逻辑坐标 L0/L1 处测得的 AD 为 A0/A1，则任意 AD 对应：
  *              L = L0 + (AD - A0) * (L1 - L0) / (A1 - A0)
  *          A1 < A0 时（X 方向反装）公式自动得到递减映射，不必单独判方向。
  *
  *          【为什么存 FLASH】
  *          校准值只跟这块屏有关，掉电就该还在。存 RAM 每次上电都要重校，
  *          产品上不可接受。这里用内部 FLASH 的最后一页（0x0807F800）当
  *          "掉电不丢的小仓库"。
  ******************************************************************************
  */
#include "bsp_touch.h"
#include "bsp_xpt2046_lcd.h"
#include "GUI.h"
#include "FreeRTOS.h"
#include "task.h"
#include "stm32f10x_flash.h"
#include <stdio.h>

/* ---------------------------------------------------------------------------
 * FLASH 存储布局
 * ------------------------------------------------------------------------- */
#define TOUCH_CAL_FLASH_ADDR    0x0807F800UL      /* 512KB 型号的最后一页（2KB/页） */
#define TOUCH_CAL_MAGIC         0x544F5543UL      /* 'TOUC'，用来判断这页是否写过 */

typedef struct
{
    uint32_t magic;
    int16_t  ax0, ax1;        /* 逻辑(40,40) 与 (280,200) 处测到的 X 通道 AD */
    int16_t  ay0, ay1;        /* 同上，Y 通道 */
    uint32_t check;           /* 简单校验：magic + 四个 AD 值 */
} TouchCalFlash_t;            /* 共 16 字节 */

/* ---------------------------------------------------------------------------
 * 模块内状态
 * ------------------------------------------------------------------------- */
static TouchCalFlash_t s_cal;
static uint8_t         s_cal_valid = 0;

/* 诊断变量：把触摸链路每一级结果暴露给 GUI，定位"点了没反应"卡在哪一级 */
uint8_t  g_td_cal = 0;
uint8_t  g_td_pen = 0;
uint16_t g_td_adx = 0;
uint16_t g_td_ady = 0;
int      g_td_x   = 0;
int      g_td_y   = 0;

/* ===========================================================================
 *  FLASH 读写
 * ========================================================================= */

static uint32_t TouchCal_Check(const TouchCalFlash_t *p)
{
    return p->magic + (uint32_t)p->ax0 + (uint32_t)p->ax1
                    + (uint32_t)p->ay0 + (uint32_t)p->ay1;
}

/**
  * @brief  从 FLASH 读取校准系数
  * @retval 1=有效 0=未写过/校验失败（需要重新校准）
  */
uint8_t Touch_LoadCal(void)
{
    const TouchCalFlash_t *p = (const TouchCalFlash_t *)TOUCH_CAL_FLASH_ADDR;

    s_cal_valid = 0;

    if (p->magic != TOUCH_CAL_MAGIC)
        return 0;
    if (p->check != TouchCal_Check(p))
        return 0;
    if (p->ax0 <= 0 || p->ax0 > 4095 || p->ax1 <= 0 || p->ax1 > 4095) return 0;
    if (p->ay0 <= 0 || p->ay0 > 4095 || p->ay1 <= 0 || p->ay1 > 4095) return 0;
    if (p->ax1 == p->ax0 || p->ay1 == p->ay0) return 0;              /* 除零保护 */

    s_cal = *p;
    s_cal_valid = 1;
    return 1;
}

/**
  * @brief  把当前校准系数写入 FLASH（整页擦除后按字编程）
  * @note   FLASH 擦写期间 CPU 取指会被总线上挂起约几十毫秒，所以只在
  *         校准完成时调用一次，不要放进高频循环里。
  */
void Touch_SaveCal(void)
{
    uint32_t *pSrc = (uint32_t *)&s_cal;
    uint32_t  i;
    uint32_t  addr = TOUCH_CAL_FLASH_ADDR;

    s_cal.magic = TOUCH_CAL_MAGIC;
    s_cal.check = TouchCal_Check(&s_cal);

    FLASH_Unlock();
    FLASH_ClearFlag(FLASH_FLAG_EOP | FLASH_FLAG_PGERR | FLASH_FLAG_WRPRTERR);

    if (FLASH_ErasePage(TOUCH_CAL_FLASH_ADDR) != FLASH_COMPLETE)
    {
        FLASH_Lock();
        printf("[TOUCH] FLASH erase failed\r\n");
        return;
    }

    for (i = 0; i < sizeof(TouchCalFlash_t) / 4; i++)
    {
        if (FLASH_ProgramWord(addr, pSrc[i]) != FLASH_COMPLETE)
        {
            FLASH_Lock();
            printf("[TOUCH] FLASH program failed at +%u\r\n", (unsigned)(i * 4));
            return;
        }
        addr += 4;
    }

    FLASH_Lock();
    s_cal_valid = 1;
    printf("[TOUCH] calibration saved: ax0=%d ax1=%d ay0=%d ay1=%d\r\n",
           s_cal.ax0, s_cal.ax1, s_cal.ay0, s_cal.ay1);
}

/* ===========================================================================
 *  AD -> 屏幕坐标
 * ========================================================================= */

/**
  * @brief  一路轴的线性映射
  * @param  ad   当前 AD
  * @param  ad0  逻辑坐标 log0 处测得的 AD
  * @param  ad1  逻辑坐标 log1 处测得的 AD
  */
static int Touch_MapAxis(int ad, int ad0, int ad1, int log0, int log1)
{
    int32_t den = (int32_t)ad1 - (int32_t)ad0;

    if (den == 0)
        return log0;                                    /* 防除零 */

    return log0 + (int)(((int32_t)(ad - ad0) * (log1 - log0)) / den);
}

static int Touch_Clamp(int v, int lo, int hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

/**
  * @brief  电阻屏 AD 有效量程判断
  * @note   正常按压时两通道 AD 落在 300~3900。0 = 松手/采样失败，
  *         4095 = 满量程浮空。校准点只要有一个越界就必须拒绝写 FLASH，
  *         否则整条映射曲线被假值带歪，表现就是"校准成功但按钮按不动"。
  */
static uint8_t Touch_AdValid(int ad)
{
    return (ad >= 300 && ad <= 3900) ? 1 : 0;
}

/* ===========================================================================
 *  对外接口
 * ========================================================================= */

void Touch_Init(void)
{
    XPT2046_Init();
    s_cal_valid = 0;
}

uint8_t Touch_IsPressed(void)
{
    return (macXPT2046_INT_Read() == macXPT2046_INT_ActiveLevel) ? 1 : 0;
}

/**
  * @brief  取一个屏幕坐标
  * @note   采样顺序：先读 X 通道再读 Y 通道，两次之间隔着一次完整的模拟 SPI
  *         传输（约 100us），足够 XPT2046 切换通道，不需要额外延时。
  */
uint8_t Touch_GetPoint(int *px, int *py)
{
    uint16_t adx, ady;
    int      x, y;

    if (!Touch_IsPressed())
        return 0;

    adx = XPT2046_ReadAdc_Fliter(XPT2046_CMD_READ_X);
    ady = XPT2046_ReadAdc_Fliter(XPT2046_CMD_READ_Y);

    if (adx == 0 || ady == 0)          /* 采样瞬间手指抬起 */
        return 0;

    if (s_cal_valid)
    {
        x = Touch_MapAxis(adx, s_cal.ax0, s_cal.ax1, TOUCH_CAL_LOG_X0, TOUCH_CAL_LOG_X1);
        y = Touch_MapAxis(ady, s_cal.ay0, s_cal.ay1, TOUCH_CAL_LOG_Y0, TOUCH_CAL_LOG_Y1);
    }
    else
    {
        /* 还没校准时给个粗略映射，只用于校准界面本身 */
        x = Touch_MapAxis(adx, 300, 3900, 0, TOUCH_SCREEN_X - 1);
        y = Touch_MapAxis(ady, 300, 3900, 0, TOUCH_SCREEN_Y - 1);
    }

    *px = Touch_Clamp(x, 0, TOUCH_SCREEN_X - 1);
    *py = Touch_Clamp(y, 0, TOUCH_SCREEN_Y - 1);
    return 1;
}

/* ===========================================================================
 *  触摸诊断（排障）
 * ========================================================================= */

/**
  * @brief  读原始 AD 并按当前生效映射算出坐标，刷新诊断变量
  * @note   与 Touch_GetPoint 用完全相同的映射分支，屏幕上显示的坐标就是
  *         业务逻辑真正拿到的值。不要求按下：松开时也读，看得到 PENIRQ 电平和 AD 底噪。
  */
void Touch_DiagPoll(void)
{
    uint16_t adx, ady;
    int      x, y;

    g_td_cal = s_cal_valid;
    g_td_pen = Touch_IsPressed();

    /* 单次直读（不经滤波），按下/松开都采，看得到原始值 */
    adx = XPT2046_ReadAdc_Single(XPT2046_CMD_READ_X);
    ady = XPT2046_ReadAdc_Single(XPT2046_CMD_READ_Y);
    g_td_adx = adx;
    g_td_ady = ady;

    if (s_cal_valid)
    {
        x = Touch_MapAxis(adx, s_cal.ax0, s_cal.ax1, TOUCH_CAL_LOG_X0, TOUCH_CAL_LOG_X1);
        y = Touch_MapAxis(ady, s_cal.ay0, s_cal.ay1, TOUCH_CAL_LOG_Y0, TOUCH_CAL_LOG_Y1);
    }
    else
    {
        x = Touch_MapAxis(adx, 300, 3900, 0, TOUCH_SCREEN_X - 1);
        y = Touch_MapAxis(ady, 300, 3900, 0, TOUCH_SCREEN_Y - 1);
    }

    g_td_x = Touch_Clamp(x, 0, TOUCH_SCREEN_X - 1);
    g_td_y = Touch_Clamp(y, 0, TOUCH_SCREEN_Y - 1);
}

/**
  * @brief  把诊断数据画到屏幕 (x0,y0) 起的三行
  * @note   PEN=PENIRQ 电平（按下应为1）；CAL=是否用 FLASH 校准值；
  *         ADX/ADY=原始 12bit；X/Y=映射后的屏幕坐标；按下时画红十字跟随。
  */
void Touch_DrawDiag(int x0, int y0)
{
    char buf[48];

    GUI_SetFont(&GUI_Font8x16);
    GUI_SetColor(GUI_MAGENTA);
    GUI_DispStringAt("[TOUCH DIAG]", x0, y0);

    snprintf(buf, sizeof(buf), "PEN:%d CAL:%d X:%3d Y:%3d",
             (int)g_td_pen, (int)g_td_cal, g_td_x, g_td_y);
    GUI_SetColor(g_td_pen ? GUI_GREEN : GUI_GRAY);
    GUI_DispStringAt(buf, x0, y0 + 20);

    snprintf(buf, sizeof(buf), "ADX:%4d ADY:%4d", (int)g_td_adx, (int)g_td_ady);
    GUI_SetColor(GUI_YELLOW);
    GUI_DispStringAt(buf, x0, y0 + 40);

    if (g_td_pen)
    {
        GUI_SetColor(GUI_RED);
        GUI_DrawHLine(g_td_y, g_td_x - 6, g_td_x + 6);
        GUI_DrawVLine(g_td_x, g_td_y - 6, g_td_y + 6);
        GUI_DrawCircle(g_td_x, g_td_y, 4);
    }
}

/* ===========================================================================
 *  两点校准
 * ========================================================================= */

/** 画一个校准十字 */
static void Touch_DrawCross(int x, int y)
{
    GUI_SetBkColor(GUI_WHITE);
    GUI_Clear();
    GUI_SetColor(GUI_BLACK);
    GUI_SetFont(&GUI_Font16_ASCII);
    GUI_DispStringHCenterAt("Touch the cross", TOUCH_SCREEN_X / 2, 100);
    GUI_DispStringHCenterAt("to calibrate", TOUCH_SCREEN_X / 2, 120);

    GUI_SetColor(GUI_RED);
    GUI_DrawHLine(y, x - 15, x + 15);
    GUI_DrawVLine(x, y - 15, y + 15);
    GUI_DrawCircle(x, y, 8);
}

/**
  * @brief  等用户在 (x,y) 按下，采样并返回该点 AD
  * @retval 1=成功 0=超时
  * @note   按下后先等 50ms 再采样：手指刚接触时压力不稳，AD 跳动大。
  */
static uint8_t Touch_SampleAt(int x, int y, int *adx, int *ady)
{
    uint32_t t0;
    uint32_t sumx = 0, sumy = 0;
    uint8_t  attempt, valid, retry;
    uint16_t sx, sy;

    Touch_DrawCross(x, y);

    /* ① 等按下（最多 15 秒）
       诊断版：等待期间实时刷新触摸链路数据，按十字的同时能看到
       PENIRQ 有没有变 1、原始 AD 有没有读数——卡在哪一级一眼可见。 */
    t0 = xTaskGetTickCount();
    while (!Touch_IsPressed())
    {
        if ((xTaskGetTickCount() - t0) > 15000)
            return 0;
        Touch_DiagPoll();
        Touch_DrawDiag(4, 180);     /* 画在屏幕中部，避开两个校准十字 */
        GUI_Delay(30);
    }

    GUI_Delay(50);              /* ② 手指稳定 */

    /* ③ 连采有效样本取平均（第一道闸）。
       XPT2046_ReadAdc_Fliter 在采样瞬间 PENIRQ 抖动/手指抬起时会返回 0，
       旧代码把 0 一起累加，5 次全 0 时算出 point=(0,0) 这种假值。
       现在：单次读到 0 就现场重采，重采仍为 0 丢弃该样本；
       最多试 15 次，凑够 5 个有效样本才算成功，不足 3 个判失败。
       失败返回 0，绝不再把假坐标交给校准流程。 */
    valid = 0;
    for (attempt = 0; attempt < 15 && valid < 5; attempt++)
    {
        sx = XPT2046_ReadAdc_Fliter(XPT2046_CMD_READ_X);
        sy = XPT2046_ReadAdc_Fliter(XPT2046_CMD_READ_Y);

        /* 0 值现场重采，最多补 2 次 */
        for (retry = 0; (sx == 0 || sy == 0) && retry < 2; retry++)
        {
            GUI_Delay(10);
            sx = XPT2046_ReadAdc_Fliter(XPT2046_CMD_READ_X);
            sy = XPT2046_ReadAdc_Fliter(XPT2046_CMD_READ_Y);
        }

        if (sx == 0 || sy == 0)
            continue;                       /* 重采仍为 0：丢弃本次样本 */

        sumx += sx;
        sumy += sy;
        valid++;
        GUI_Delay(10);
    }

    if (valid < 3)                          /* 有效样本太少，宁可判失败也不给假值 */
    {
        printf("[TOUCH] sample failed at (%d,%d): only %d/5 valid\r\n", x, y, valid);
        return 0;
    }

    *adx = (int)(sumx / valid);
    *ady = (int)(sumy / valid);

    /* ④ 等手指抬起，避免同一次按压被当成两个点 */
    t0 = xTaskGetTickCount();
    while (Touch_IsPressed())
    {
        if ((xTaskGetTickCount() - t0) > 5000)
            break;
        GUI_Delay(10);
    }

    return 1;
}

void Touch_Calibrate(void)
{
    int ax0, ay0, ax1, ay1;

    printf("[TOUCH] calibration start\r\n");

    if (!Touch_SampleAt(TOUCH_CAL_LOG_X0, TOUCH_CAL_LOG_Y0, &ax0, &ay0))
    {
        printf("[TOUCH] calibration timeout at point 1\r\n");
        return;
    }

    if (!Touch_SampleAt(TOUCH_CAL_LOG_X1, TOUCH_CAL_LOG_Y1, &ax1, &ay1))
    {
        printf("[TOUCH] calibration timeout at point 2\r\n");
        return;
    }

    printf("[TOUCH] point1 AD=(%d,%d)  point2 AD=(%d,%d)\r\n", ax0, ay0, ax1, ay1);

    /* 【第二道闸】任一点的 X/Y AD 必须落在 300~3900。
       松手/接触不良时读到 0 或 4095，两点差值照样可能够大，
       旧代码会把它当有效值写进 FLASH，导致 about 按不动。
       这里直接拒绝、不写 FLASH，提示用户重按。 */
    if (!Touch_AdValid(ax0) || !Touch_AdValid(ay0) ||
        !Touch_AdValid(ax1) || !Touch_AdValid(ay1))
    {
        printf("[TOUCH] calibration rejected: AD out of range (300~3900)\r\n");
        return;
    }

    /* 两个点靠太近说明采到的不是两个不同的位置，判为无效 */
    if ((ax1 - ax0) > -200 && (ax1 - ax0) < 200)
    {
        printf("[TOUCH] calibration rejected: X range too small\r\n");
        return;
    }
    if ((ay1 - ay0) > -200 && (ay1 - ay0) < 200)
    {
        printf("[TOUCH] calibration rejected: Y range too small\r\n");
        return;
    }

    s_cal.magic = TOUCH_CAL_MAGIC;
    s_cal.ax0   = (int16_t)ax0;
    s_cal.ax1   = (int16_t)ax1;
    s_cal.ay0   = (int16_t)ay0;
    s_cal.ay1   = (int16_t)ay1;

    Touch_SaveCal();
}
