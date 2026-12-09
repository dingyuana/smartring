#ifndef __BSP_DHT11_H
#define __BSP_DHT11_H

#include "stm32f10x.h"

/* ---------------------------------------------------------------------------
 * DHT11 硬件映射（野火指南者开发板）
 *   DATA = PE6，接板载 DHT11 插座；VCC 3.3V，数据线已有上拉电阻
 *   ⚠ 网上正点原子教程写 PG11，那是战舰版——本工程以指南者 PE6 为准
 * ------------------------------------------------------------------------- */
#define DHT11_GPIO_CLK       RCC_APB2Periph_GPIOE
#define DHT11_GPIO_PORT      GPIOE
#define DHT11_GPIO_PIN       GPIO_Pin_6

#define DHT11_Dout_0()       GPIO_ResetBits(DHT11_GPIO_PORT, DHT11_GPIO_PIN)
#define DHT11_Dout_1()       GPIO_SetBits(DHT11_GPIO_PORT, DHT11_GPIO_PIN)
#define DHT11_Dout_IN()      GPIO_ReadInputDataBit(DHT11_GPIO_PORT, DHT11_GPIO_PIN)

/** 一次完整传输 40bit：湿度整数 + 湿度小数 + 温度整数 + 温度小数 + 校验和 */
typedef struct
{
    uint8_t humi_int;
    uint8_t humi_deci;
    uint8_t temp_int;
    uint8_t temp_deci;
    uint8_t check_sum;
} DHT11_Data_TypeDef;

/** 读取结果码：区分失败阶段，便于现场定位是接线问题还是时序问题 */
#define DHT11_OK            0   /* 成功 */
#define DHT11_ERR_NO_RESP   1   /* 从机无响应：起始信号后一直没等到低电平 */
#define DHT11_ERR_LOW       2   /* 响应低电平超时（>200us 未结束） */
#define DHT11_ERR_HIGH      3   /* 响应高电平超时 */
#define DHT11_ERR_BIT       4   /* 读 40bit 过程中某位超时 */
#define DHT11_ERR_CHECK     5   /* 数据读到了，但校验和不对（典型时序偏移） */

void DHT11_Init(void);
uint8_t DHT11_Read_TempAndHumidity(DHT11_Data_TypeDef *DHT11_Data);

#endif /* __BSP_DHT11_H */
