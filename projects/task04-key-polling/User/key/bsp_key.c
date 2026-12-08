/**
  ******************************************************************************
  * @file    bsp_key.c
  * @brief   GPIO 输入 · 按键扫描（轮询方式，无中断）
  * @note    本模块故意采用阻塞式扫描，让学生亲眼看到「轮询慢」：
  *          1) 主循环跑完 500ms 空循环延时才轮到扫描 —— 响应延迟
  *          2) Key_Scan 内部 while 死等按键释放 —— 按住期间 CPU 被独占
  *          下一章改用 EXTI 中断后，这两点会被彻底解决，形成强对比。
  ******************************************************************************
  */
#include "bsp_key.h"

/**
  * @brief  配置 KEY1(PA0) / KEY2(PC13) 为浮空输入
  * @note   输入模式选择依据：按键硬件已接下拉电阻，未按下时电平稳定为低，
  *         按下时接 3.3V 变高。此时用 GPIO_Mode_IN_FLOATING（浮空输入）即可，
  *         不需要再开内部上拉/下拉，避免与外部电阻冲突。
  *         若硬件没有外部电阻，则必须改用 GPIO_Mode_IPD（下拉输入）。
  */
void Key_GPIO_Config(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;

    /* 1. 开时钟：输入端同样要开 GPIO 时钟，否则读不到电平 */
    RCC_APB2PeriphClockCmd(KEY1_GPIO_CLK | KEY2_GPIO_CLK, ENABLE);

    /* 2. KEY1 = PA0，浮空输入 */
    GPIO_InitStructure.GPIO_Pin  = KEY1_GPIO_PIN;
    GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IN_FLOATING;
    GPIO_Init(KEY1_GPIO_PORT, &GPIO_InitStructure);

    /* 3. KEY2 = PC13，浮空输入 */
    GPIO_InitStructure.GPIO_Pin  = KEY2_GPIO_PIN;
    GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IN_FLOATING;
    GPIO_Init(KEY2_GPIO_PORT, &GPIO_InitStructure);
}

/**
  * @brief  轮询扫描按键：读一次输入数据位，判断是否按下
  * @param  GPIOx   端口，如 GPIOA / GPIOC
  * @param  GPIO_Pin 引脚，如 GPIO_Pin_0
  * @retval KEY_ON(1) 按下一次；KEY_OFF(0) 未按下
  * @note   【教学重点 · 慢点2】while 死等释放：
  *         按键按下后 CPU 卡在这个 while 里一直读电平，直到松手才返回。
  *         期间主循环完全停摆 —— LED 不换色、蜂鸣器不响应另一个键。
  *         这是「轮询 + 阻塞」最典型的代价，下一章用中断即可消除。
  */
uint8_t Key_Scan(GPIO_TypeDef* GPIOx, uint16_t GPIO_Pin)
{
    /* GPIO_ReadInputDataBit 是 GPIO 输入的核心库函数：读 IDR 寄存器的某一位 */
    if (GPIO_ReadInputDataBit(GPIOx, GPIO_Pin) == KEY_ON)
    {
        while (GPIO_ReadInputDataBit(GPIOx, GPIO_Pin) == KEY_ON);  /* 死等释放 */
        return KEY_ON;
    }
    else
    {
        return KEY_OFF;
    }
}
