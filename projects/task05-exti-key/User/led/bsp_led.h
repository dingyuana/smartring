/**
  ******************************************************************************
  * @file    bsp_led.h
  * @brief   RGB 三色 LED 驱动 · 低电平点亮
  * @note    指南者板载全彩 LED：R=PB0 / G=PB1 / B=PB5，输出低电平时点亮
  ******************************************************************************
  */
#ifndef __BSP_LED_H
#define __BSP_LED_H

#include "stm32f10x.h"

/* ---------- 硬件宏：换板只改这里 ---------- */
#define macLED_R_GPIO_PORT   GPIOB
#define macLED_R_GPIO_CLK    RCC_APB2Periph_GPIOB
#define macLED_R_GPIO_PIN    GPIO_Pin_0      /* 红 */

#define macLED_G_GPIO_PORT   GPIOB
#define macLED_G_GPIO_CLK    RCC_APB2Periph_GPIOB
#define macLED_G_GPIO_PIN    GPIO_Pin_1      /* 绿 */

#define macLED_B_GPIO_PORT   GPIOB
#define macLED_B_GPIO_CLK    RCC_APB2Periph_GPIOB
#define macLED_B_GPIO_PIN    GPIO_Pin_5      /* 蓝 */

/* ---------- 单色：低电平有效 ---------- */
/* GN=0 表示不亮该色（输出高）；GN=1 表示点亮该色（输出低） */
#define LED_R(GN)   if (GN) GPIO_ResetBits(macLED_R_GPIO_PORT, macLED_R_GPIO_PIN); \
                    else    GPIO_SetBits(macLED_R_GPIO_PORT, macLED_R_GPIO_PIN)
#define LED_G(GN)   if (GN) GPIO_ResetBits(macLED_G_GPIO_PORT, macLED_G_GPIO_PIN); \
                    else    GPIO_SetBits(macLED_G_GPIO_PORT, macLED_G_GPIO_PIN)
#define LED_B(GN)   if (GN) GPIO_ResetBits(macLED_B_GPIO_PORT, macLED_B_GPIO_PIN); \
                    else    GPIO_SetBits(macLED_B_GPIO_PORT, macLED_B_GPIO_PIN)

/* ---------- 混色：一次设置三路电平，避免中间态闪烁 ---------- */
#define LED_COLOR(R_ON, G_ON, B_ON)   do {                        \
        LED_R(R_ON);                                              \
        LED_G(G_ON);                                              \
        LED_B(B_ON);                                              \
    } while (0)

/* ---------- 8 种预定义颜色（红绿蓝三原色组合） ---------- */
/* 用真正的函数而非宏，main.c 才能把它们放进函数指针数组做循环表 */
void LED_RED(void);       /* 红 */
void LED_GREEN(void);     /* 绿 */
void LED_BLUE(void);      /* 蓝 */
void LED_YELLOW(void);    /* 黄 = 红 + 绿 */
void LED_PURPLE(void);    /* 紫 = 红 + 蓝 */
void LED_CYAN(void);      /* 青 = 绿 + 蓝 */
void LED_WHITE(void);     /* 白 = 红 + 绿 + 蓝 */
void LED_ALL_OFF(void);   /* 全灭 */

void LED_GPIO_Config(void);

#endif /* __BSP_LED_H */
