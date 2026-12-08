/**
  ******************************************************************************
  * @file    bsp_usart.c
  * @brief   USART1 串口模块：PA9(TX)/PA10(RX) + RXNE 接收中断 + printf 重定向
  * @note    本文件只负责「串口怎么配置、字节怎么发」；
  *          中断服务函数 ISR 写在 main.c（模板的 stm32f10x_it.c 未挂进 Keil 工程）。
  *          教学主线：用串口这个新中断源，再次验证任务 5 学到的中断六步链路。
  ******************************************************************************
  */
#include "bsp_usart.h"

/**
  * @brief  配置 NVIC：USART1 中断通道
 * @note   【★ FreeRTOS 硬约束】本 ISR 要调用 xQueueSendFromISR()，所以抢占优先级
 *         数值必须 ≥ configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY(5)——否则会进
 *         FreeRTOS 临界区时仍抢先，破坏内核数据结构（HardFault 隐患）。
 *         改用 PriorityGroup_4（4 位抢占、0 位子），抢占设 6，两个按键同理设 6。
 *         注意：数值越大优先级越低，6 比内核临界区(5)低一级，安全。
 */
static void USART1_NVIC_Config(void)
{
    NVIC_InitTypeDef NVIC_InitStructure;

    NVIC_PriorityGroupConfig(NVIC_PriorityGroup_4);

    NVIC_InitStructure.NVIC_IRQChannel                   = DEBUG_USART_IRQn;
    NVIC_InitStructure.NVIC_IRQChannelPreemptionPriority = 6;
    NVIC_InitStructure.NVIC_IRQChannelSubPriority        = 0;
    NVIC_InitStructure.NVIC_IRQChannelCmd                = ENABLE;
    NVIC_Init(&NVIC_InitStructure);
}

/**
  * @brief  配置 USART1：115200 8-N-1，收发全双工，使能接收中断
  * @note   【中断复现2】配置链路五步：
  *         ① 开时钟（GPIOA + USART1，都在 APB2）——不需要 AFIO
  *         ② TX=PA9 复用推挽输出；RX=PA10 浮空输入
  *         ③ USART_Init() 设波特率/字长/停止位/校验位/收发模式
  *         ④ USART_ITConfig(RXNE, ENABLE) 打开「接收中断开关」（外设级）
  *         ⑤ USART1_NVIC_Config() 打开「内核级开关」——两级开关缺一不可
  */
void USART1_Config(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;
    USART_InitTypeDef USART_InitStructure;

    /* ① 开时钟：GPIOA + USART1 同属 APB2，一条语句即可；无 AFIO（默认引脚，不重映射） */
    RCC_APB2PeriphClockCmd(DEBUG_USART_GPIO_CLK | DEBUG_USART_CLK, ENABLE);

    /* ② TX = PA9：复用推挽输出，引脚交给 USART1 外设控制 */
    GPIO_InitStructure.GPIO_Pin   = DEBUG_USART_TX_PIN;
    GPIO_InitStructure.GPIO_Mode  = GPIO_Mode_AF_PP;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(DEBUG_USART_TX_PORT, &GPIO_InitStructure);

    /* RX = PA10：浮空输入，接收 CH340 送来的电平 */
    GPIO_InitStructure.GPIO_Pin  = DEBUG_USART_RX_PIN;
    GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IN_FLOATING;
    GPIO_Init(DEBUG_USART_RX_PORT, &GPIO_InitStructure);

    /* ③ USART 参数：115200 / 8 数据位 / 1 停止位 / 无校验 / 无流控 / 收发全双工 */
    USART_InitStructure.USART_BaudRate            = DEBUG_USART_BAUDRATE;
    USART_InitStructure.USART_WordLength          = USART_WordLength_8b;
    USART_InitStructure.USART_StopBits            = USART_StopBits_1;
    USART_InitStructure.USART_Parity              = USART_Parity_No;
    USART_InitStructure.USART_HardwareFlowControl = USART_HardwareFlowControl_None;
    USART_InitStructure.USART_Mode                = USART_Mode_Rx | USART_Mode_Tx;
    USART_Init(DEBUG_USARTx, &USART_InitStructure);

    /* ④ 外设级中断开关：收到一个字节（RXNE 置位）就发中断请求 */
    USART_ITConfig(DEBUG_USARTx, USART_IT_RXNE, ENABLE);

    /* ⑤ 内核级中断开关：NVIC 使能 USART1_IRQn */
    USART1_NVIC_Config();

    /* ⑥ 最后使能串口外设本身 */
    USART_Cmd(DEBUG_USARTx, ENABLE);
}

/**
  * @brief  阻塞式发送单字节
  * @note   TXE=1 表示发送数据寄存器空，可以写下一个字节。
  */
void USART1_SendByte(uint8_t ch)
{
    USART_SendData(DEBUG_USARTx, ch);
    while (USART_GetFlagStatus(DEBUG_USARTx, USART_FLAG_TXE) == RESET);
}

/**
  * @brief  printf 重定向：让 fputc 走 USART1 发送
  * @note   Keil 勾了 Use MicroLIB（工程 useUlib=1），所以stdio的底层输出会调到 fputc。
  *         注意：重定向后 printf 是阻塞的（每字节等 TXE），不要在 ISR 里调用 printf，
  *         否则 ISR 变长，违背任务 5 的 ISR 三原则。
  */
int fputc(int ch, FILE *f)
{
    (void)f;                       /* 形参未使用，显式丢弃避免告警 */
    USART1_SendByte((uint8_t)ch);
    return ch;
}
