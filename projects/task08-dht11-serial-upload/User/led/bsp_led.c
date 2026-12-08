/**
  ******************************************************************************
  * @file    bsp_led.c
  * @brief   RGB 三色 LED 驱动实现 · 标准库四步配置法
  ******************************************************************************
  */
#include "bsp_led.h"

/**
  * @brief  初始化 RGB LED 的三个 GPIO（PB0/PB1/PB5）
  * @note   低电平点亮，所以初始化末尾要输出高电平让三色全灭
  */
void LED_GPIO_Config(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;

    /* 1. 开时钟：三路都在 GPIOB，一次打开 */
    RCC_APB2PeriphClockCmd(macLED_R_GPIO_CLK | macLED_G_GPIO_CLK | macLED_B_GPIO_CLK, ENABLE);

    /* 2. 填结构体：三路都是推挽输出 */
    GPIO_InitStructure.GPIO_Pin   = macLED_R_GPIO_PIN | macLED_G_GPIO_PIN | macLED_B_GPIO_PIN;
    GPIO_InitStructure.GPIO_Mode  = GPIO_Mode_Out_PP;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;

    /* 3. 库函数写寄存器 */
    GPIO_Init(GPIOB, &GPIO_InitStructure);

    /* 4. 设初态：输出高电平 = 全灭（低电平点亮，这里逻辑要反过来） */
    LED_ALL_OFF();
}

/* ---------- 8 种颜色：调用混色宏一次设置三路电平 ---------- */
void LED_RED(void)     { LED_COLOR(1, 0, 0); }
void LED_GREEN(void)   { LED_COLOR(0, 1, 0); }
void LED_BLUE(void)    { LED_COLOR(0, 0, 1); }
void LED_YELLOW(void)  { LED_COLOR(1, 1, 0); }
void LED_PURPLE(void)  { LED_COLOR(1, 0, 1); }
void LED_CYAN(void)    { LED_COLOR(0, 1, 1); }
void LED_WHITE(void)   { LED_COLOR(1, 1, 1); }
void LED_ALL_OFF(void) { LED_COLOR(0, 0, 0); }
