/**
  ******************************************************************************
  * @file    bsp_xpt2046_lcd.c
  * @brief   XPT2046 电阻触摸屏驱动（GPIO 模拟 SPI 时序）
  * @note    【为什么用模拟 SPI 不用硬件 SPI】
  *          XPT2046 只要 CLK/MOSI/MISO/CS 四根线，速率要求很低（<2MHz）。
  *          用 GPIO 翻转模拟，既省下一个硬件 SPI 外设，又便于学生用示波器
  *          一根一根线对照时序图 —— 这是"看懂时序"最直观的方式。
  *
  *          【时序】一次完整读坐标 =
  *            ① 拉低 CS，选中芯片
  *            ② 发 8bit 控制字（MOSI 在 CLK 上升沿被打入）
  *            ③ 读 12bit 转换结果（MISO 在 CLK 下降沿变化）
  *            ④ 拉高 CS
  ******************************************************************************
  */
#include "bsp_xpt2046_lcd.h"
#include "bsp_delay.h"

static void     XPT2046_GPIO_SPI_Config(void);
static void     XPT2046_WriteCMD(uint8_t ucCmd);
static uint16_t XPT2046_ReadCMD(void);

/**
  * @brief  XPT2046 初始化：只配置 GPIO，不做校准
  */
void XPT2046_Init(void)
{
    XPT2046_GPIO_SPI_Config();
}

/**
  * @brief  配置模拟 SPI 的四根线 + 中断脚
  * @note   CLK/MOSI/CS 输出推挽，MISO/INT 上拉输入
  */
static void XPT2046_GPIO_SPI_Config(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;

    RCC_APB2PeriphClockCmd(macXPT2046_SPI_GPIO_CLK | macXPT2046_INT_GPIO_CLK, ENABLE);

    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;

    /* CLK / MOSI / CS：推挽输出 */
    GPIO_InitStructure.GPIO_Mode = GPIO_Mode_Out_PP;

    GPIO_InitStructure.GPIO_Pin = macXPT2046_SPI_CLK_PIN;
    GPIO_Init(macXPT2046_SPI_CLK_PORT, &GPIO_InitStructure);

    GPIO_InitStructure.GPIO_Pin = macXPT2046_SPI_MOSI_PIN;
    GPIO_Init(macXPT2046_SPI_MOSI_PORT, &GPIO_InitStructure);

    GPIO_InitStructure.GPIO_Pin = macXPT2046_SPI_CS_PIN;
    GPIO_Init(macXPT2046_SPI_CS_PORT, &GPIO_InitStructure);

    /* MISO / INT：上拉输入 */
    GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IPU;

    GPIO_InitStructure.GPIO_Pin = macXPT2046_SPI_MISO_PIN;
    GPIO_Init(macXPT2046_SPI_MISO_PORT, &GPIO_InitStructure);

    GPIO_InitStructure.GPIO_Pin = macXPT2046_INT_GPIO_PIN;
    GPIO_Init(macXPT2046_INT_GPIO_PORT, &GPIO_InitStructure);

    macXPT2046_CS_DISABLE();
    macXPT2046_CLK_LOW();
}

/**
  * @brief  发 8bit 控制字（MOSI 在 CLK 上升沿被 XPT2046 采样）
  */
static void XPT2046_WriteCMD(uint8_t ucCmd)
{
    uint8_t i;

    macXPT2046_MOSI_0();
    macXPT2046_CLK_LOW();

    for (i = 0; i < 8; i++)
    {
        ((ucCmd >> (7 - i)) & 0x01) ? macXPT2046_MOSI_1() : macXPT2046_MOSI_0();
        Delay_us(5);

        macXPT2046_CLK_HIGH();
        Delay_us(5);
        macXPT2046_CLK_LOW();
    }
}

/**
  * @brief  读 12bit 转换结果（MSB 先行）
  */
static uint16_t XPT2046_ReadCMD(void)
{
    uint8_t  i;
    uint16_t usBuf = 0;

    macXPT2046_MOSI_0();
    macXPT2046_CLK_HIGH();

    for (i = 0; i < 12; i++)
    {
        macXPT2046_CLK_LOW();
        usBuf |= (uint16_t)((uint16_t)macXPT2046_MISO() << (11 - i));
        macXPT2046_CLK_HIGH();
    }

    return usBuf;
}

/**
  * @brief  单次采样一个通道
  * @param  ucCmd：XPT2046_CMD_READ_X 或 XPT2046_CMD_READ_Y
  * @retval 0~4095 的原始 AD 值
  */
uint16_t XPT2046_ReadAdc_Single(uint8_t ucCmd)
{
    uint16_t adc;

    macXPT2046_CS_ENABLE();     /* 选中芯片 */
    XPT2046_WriteCMD(ucCmd);    /* 发控制字 */
    adc = XPT2046_ReadCMD();    /* 读 12bit 结果 */
    macXPT2046_CS_DISABLE();

    return adc;
}

/**
  * @brief  带滤波的采样：连采 3 次取中值，抵消偶发跳码
  * @note   【为什么必须滤波】电阻屏单次采样抖动可达几十个码，
  *         直接把单次值当坐标会让手指"抖"，落点判断就不准了。
  *         取中值比取平均更抗"离群点"（一次误采样不会污染结果）。
  * @note   未按下时直接返回 0，避免空采样把坐标系搞乱。
  */
uint16_t XPT2046_ReadAdc_Fliter(uint8_t ucCmd)
{
    uint16_t a, b, c, tmp;

    if (macXPT2046_INT_Read() != macXPT2046_INT_ActiveLevel)
        return 0;               /* 没有触摸 */

    a = XPT2046_ReadAdc_Single(ucCmd);
    b = XPT2046_ReadAdc_Single(ucCmd);
    c = XPT2046_ReadAdc_Single(ucCmd);

    /* 三数排序，取中间那个 */
    if (a > b) { tmp = a; a = b; b = tmp; }
    if (b > c) { tmp = b; b = c; c = tmp; }
    if (a > b) { tmp = a; a = b; b = tmp; }

    return b;
}
