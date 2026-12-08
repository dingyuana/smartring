/**
  ******************************************************************************
  * @file    bsp_dht11.c
  * @brief   DHT11 单总线温湿度采集（PE6）+ 校验和验证
  * @note    时序延时用任务 7 的 SysTick 精确时基 Delay_us()（硬件节拍，不再靠空循环估算）。
  *          读取过程【精细屏蔽】USART1/EXTI0/EXTI15_10 三个中断——防止串口/按键
  *          打断 us 级时序；但【保留 SysTick】——因为 Delay_us() 靠它的 ISR 递减计数，
  *          若用 __disable_irq() 关总中断会把时基一起关掉 → Delay_us() 死等死锁。
  *          ★ 本课核心：从「粗暴关总中断」进化到「只关会捣乱的中断」，是中断教学的进阶案例。
  ******************************************************************************
  */
#include "bsp_dht11.h"
#include "bsp_systick.h"

static void DHT11_GPIO_Config(void);
static void DHT11_Mode_IPU(void);
static void DHT11_Mode_Out_PP(void);
static uint8_t DHT11_ReadByte(void);

/** 超时保护：防止传感器没插/坏了时，while 死等把系统锁死
 *  200 × (Delay_us(1)≈1us + GPIO_ReadInputDataBit≈0.5us) ≈ 300us > 80us 响应宽度 */
#define DHT11_TIMEOUT  200

/** 失败阶段标记：让串口打印出具体错在哪一步，避免瞎猜接线还是时序 */
static uint8_t s_dht11_err = DHT11_OK;

void DHT11_Init(void)
{
    DHT11_GPIO_Config();
    DHT11_Dout_1();        /* 空闲时数据线保持高电平 */
}

static void DHT11_GPIO_Config(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;

    RCC_APB2PeriphClockCmd(DHT11_GPIO_CLK, ENABLE);

    GPIO_InitStructure.GPIO_Pin   = DHT11_GPIO_PIN;
    GPIO_InitStructure.GPIO_Mode  = GPIO_Mode_Out_PP;   /* 先配推挽输出，主机要发起始信号 */
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(DHT11_GPIO_PORT, &GPIO_InitStructure);
}

/** 切上拉输入：读 DHT11 送来的电平（数据线有上拉电阻，空闲为高） */
static void DHT11_Mode_IPU(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;

    GPIO_InitStructure.GPIO_Pin  = DHT11_GPIO_PIN;
    GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IPU;
    GPIO_Init(DHT11_GPIO_PORT, &GPIO_InitStructure);
}

/** 切推挽输出：主机发起始信号用 */
static void DHT11_Mode_Out_PP(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;

    GPIO_InitStructure.GPIO_Pin   = DHT11_GPIO_PIN;
    GPIO_InitStructure.GPIO_Mode  = GPIO_Mode_Out_PP;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(DHT11_GPIO_PORT, &GPIO_InitStructure);
}

/**
  * @brief  读一个字节（MSB 先行）
  * @note   每位以 50us 低电平开始；随后高电平 26~28us = 0，70us = 1。
  *         在检测到低电平结束后延时 40us 采样：仍是高 → 1，已变低 → 0。
  */
static uint8_t DHT11_ReadByte(void)
{
    uint8_t i, temp = 0;
    uint16_t retry;

    for (i = 0; i < 8; i++)
    {
        /* 等 50us 低电平开始（带超时） */
        retry = 0;
        while (DHT11_Dout_IN() == Bit_SET)
        {
            if (++retry > DHT11_TIMEOUT)
            {
                s_dht11_err = DHT11_ERR_BIT;   /* 等不到新数据位 */
                return 0;
            }
            Delay_us(1);
        }

        /* 低电平已来，等它结束 */
        retry = 0;
        while (DHT11_Dout_IN() == Bit_RESET)
        {
            if (++retry > DHT11_TIMEOUT)
            {
                s_dht11_err = DHT11_ERR_BIT;   /* 50us 低电平没结束 */
                return 0;
            }
            Delay_us(1);
        }

        /* ★ 高电平开始后 40us 采样：0 已结束(=低)，1 还在(=高) */
        Delay_us(40);

        if (DHT11_Dout_IN() == Bit_SET)
        {
            temp |= (uint8_t)(0x01 << (7 - i));   /* MSB 先行 */

            /* 等这一位的高电平结束，准备下一位 */
            retry = 0;
            while (DHT11_Dout_IN() == Bit_SET)
            {
                if (++retry > DHT11_TIMEOUT) break;
                Delay_us(1);
            }
        }
    }

    return temp;
}

/**
  * @brief  完整读一次温湿度
  * @retval 0=成功，1=失败（无响应/超时/校验和错）
  * @note   【时序六步】
  *         ① 主机拉低 ≥18ms（起始信号）
  *         ② 主机拉高 20~40us，切输入
  *         ③ 从机拉低 80us 响应，再拉高 80us
  *         ④ 主机读 5 字节 40bit（MSB 先行）
  *         ⑤ 切回输出、拉高，释放总线
  *         ⑥ 校验和 = 前四字节之和的低 8 位
  */
uint8_t DHT11_Read_TempAndHumidity(DHT11_Data_TypeDef *DHT11_Data)
{
    uint16_t retry;
    uint8_t result = DHT11_ERR_CHECK;

    s_dht11_err = DHT11_OK;   /* 每次读取前清空上次的失败阶段 */

    DHT11_Mode_Out_PP();

    /* ① 主机拉低 20ms（数据手册要求 ≥18ms，留 2ms 余量） */
    DHT11_Dout_0();
    Delay_us(20000);   /* 不用 Delay_ms 宏：keil 下宏展开的 cast 会触发 #191-D 告警 */

    /* ② 主机拉高 30us（要求 20~40us） */
    DHT11_Dout_1();
    Delay_us(30);

    /* 切输入，等待从机响应 */
    DHT11_Mode_IPU();

    /* ★ 精细屏蔽：只关会打断 us 时序的 USART/按键中断，保留 SysTick 时基。
     *   不可用 __disable_irq()——那会连 SysTick 一起关掉，Delay_us() 死等。
     *   NVIC_DisableIRQ 是 core_cm3.h 内联函数，零库新增。 */
    NVIC_DisableIRQ(USART1_IRQn);
    NVIC_DisableIRQ(EXTI0_IRQn);
    NVIC_DisableIRQ(EXTI15_10_IRQn);

    /* ③ 检测从机 80us 低电平响应（带超时） */
    retry = 0;
    while (DHT11_Dout_IN() == Bit_SET)
    {
        if (++retry > DHT11_TIMEOUT)
        {
            s_dht11_err = DHT11_ERR_NO_RESP;   /* 从机没拉低：查接线/起始信号 */
            goto dht11_exit;
        }
        Delay_us(1);
    }

    /* 等低电平响应结束 */
    retry = 0;
    while (DHT11_Dout_IN() == Bit_RESET)
    {
        if (++retry > DHT11_TIMEOUT)
        {
            s_dht11_err = DHT11_ERR_LOW;
            goto dht11_exit;
        }
        Delay_us(1);
    }

    /* 等高电平结束（从机准备发数据的 80us 高电平） */
    retry = 0;
    while (DHT11_Dout_IN() == Bit_SET)
    {
        if (++retry > DHT11_TIMEOUT)
        {
            s_dht11_err = DHT11_ERR_HIGH;
            goto dht11_exit;
        }
        Delay_us(1);
    }

    /* ④ 读 40bit = 5 字节 */
    DHT11_Data->humi_int  = DHT11_ReadByte();
    DHT11_Data->humi_deci = DHT11_ReadByte();
    DHT11_Data->temp_int  = DHT11_ReadByte();
    DHT11_Data->temp_deci = DHT11_ReadByte();
    DHT11_Data->check_sum = DHT11_ReadByte();

    /* ⑤ 释放总线 */
    DHT11_Mode_Out_PP();
    DHT11_Dout_1();

    /* ⑥ 校验和：前四字节和的低 8 位（读位阶段若已超时，直接回报该阶段错误） */
    if (s_dht11_err != DHT11_OK)
    {
        result = s_dht11_err;
    }
    else if (DHT11_Data->check_sum == (uint8_t)(DHT11_Data->humi_int +
                                                DHT11_Data->humi_deci +
                                                DHT11_Data->temp_int +
                                                DHT11_Data->temp_deci))
    {
        result = DHT11_OK;   /* SUCCESS */
    }

dht11_exit:
    /* 无论成功失败都要恢复中断，否则串口/按键从此失灵 */
    NVIC_EnableIRQ(USART1_IRQn);
    NVIC_EnableIRQ(EXTI0_IRQn);
    NVIC_EnableIRQ(EXTI15_10_IRQn);
    return result;
}
