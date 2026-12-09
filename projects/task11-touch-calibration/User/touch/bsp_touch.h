/**
  ******************************************************************************
  * @file    bsp_touch.h
  * @brief   触摸输入层：原始 AD -> 屏幕坐标、两点校准、校准系数 FLASH 持久化
  * @note    【分层设计】
  *            底层 bsp_xpt2046_lcd.c  只负责"把 XPT2046 的时序跑对"，输出 0~4095
  *            本文件 bsp_touch.c        负责"AD 值怎么变成屏幕像素"以及校准
  *            上层 app_gui.c            只调 Touch_GetPoint() 拿坐标
  *          这样换屏、换触摸芯片时，只需要动底层，上层界面代码一行不用改。
  ******************************************************************************
  */
#ifndef __BSP_TOUCH_H
#define __BSP_TOUCH_H

#include "stm32f10x.h"

/* 屏幕分辨率（与 LCDConf 保持一致）：竖屏 240x320 */
#define TOUCH_SCREEN_X      240
#define TOUCH_SCREEN_Y      320

/* 两点校准选用的逻辑坐标（离边远一点，手指好按，也不容易被边框挡住） */
#define TOUCH_CAL_LOG_X0    40
#define TOUCH_CAL_LOG_Y0    40
#define TOUCH_CAL_LOG_X1    200
#define TOUCH_CAL_LOG_Y1    280

/** 初始化触摸（配置 GPIO，不校准） */
void    Touch_Init(void);

/** 当前是否有手指按下 */
uint8_t Touch_IsPressed(void);

/**
  * @brief  取一个屏幕坐标点
  * @param  px, py：输出，屏幕像素坐标
  * @retval 1=有按下且取到坐标  0=没按下
  * @note   只负责"取值"，不做按边缘检测；按键/触摸的"按下瞬间"由上层判断。
  */
uint8_t Touch_GetPoint(int *px, int *py);

/** 从 FLASH 读取校准系数，成功返回 1（上电时调用） */
uint8_t Touch_LoadCal(void);

/** 把当前校准系数写入 FLASH */
void    Touch_SaveCal(void);

/**
  * @brief  交互式两点校准（阻塞，必须在调度器启动后调用）
  * @note   依次在左上、右下画十字，等用户按下采集，结束后自动写 FLASH。
  */
void    Touch_Calibrate(void);

/* ---------- 触摸诊断（排障用：把原始 AD 和映射结果暴露给界面显示） ---------- */
extern uint8_t  g_td_cal;      /* 当前是否启用 FLASH 校准值：1=校准映射 0=默认端点 */
extern uint8_t  g_td_pen;      /* PENIRQ：1=按下，0=松开 */
extern uint16_t g_td_adx;      /* X 通道原始 AD（未滤波） */
extern uint16_t g_td_ady;      /* Y 通道原始 AD */
extern int      g_td_x;        /* 当前映射得到的屏幕 X */
extern int      g_td_y;        /* 当前映射得到的屏幕 Y */
/** 刷新上面 5 个诊断变量（不要求按下；GUI 每次轮询调一次） */
void    Touch_DiagPoll(void);
/** 把诊断数据画到屏幕 (x0,y0) 起的位置；按下时叠加红十字 */
void    Touch_DrawDiag(int x0, int y0);

#endif /* __BSP_TOUCH_H */
