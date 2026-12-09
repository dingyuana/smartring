/**
  ******************************************************************************
  * @file    main.c
  * @brief   STM32 智能手环实训 · 任务 12 · MPU6050 运动数据监控
  * @note    在任务11（emWin + 触摸）基础上加第 7 个任务 IMU_Task：
  *          I2C(PB6/PB7) 读 MPU6050 六轴 + 芯片温度，100Hz 采样，
  *          跑自写动态阈值计步算法，通过 g_imu_queue 送给 GUI 运动页。
  *          main() 仍然是三件事：硬件初始化 → 建启动任务 → 启动调度器。
  *          其余 6 个业务任务的逻辑零改动。
  ******************************************************************************
  */
#include "stm32f10x.h"
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "semphr.h"

#include "bsp_usart.h"
#include "bsp_exti.h"
#include "bsp_led.h"
#include "bsp_beep.h"
#include "bsp_delay.h"
#include "bsp_dht11.h"
#include "bsp_ili9341_lcd.h"
#include "bsp_touch.h"
#include "bsp_i2c.h"
#include "app_config.h"

/* 任务句柄 */
static TaskHandle_t AppTaskCreate_Handle = NULL;

/* 内部函数声明 */
static void AppTaskCreate(void *pvParameters);
static void BSP_Init(void);

/**
  * @brief  栈溢出钩子（configCHECK_FOR_STACK_OVERFLOW = 2 时由内核调用）
  * @note   任务栈写穿边框时触发。这里停下来并打印任务名，方便定位是哪个任务栈给小了。
  */
void vApplicationStackOverflowHook(TaskHandle_t xTask, char *pcTaskName)
{
    (void)xTask;
    printf("\r\n[FATAL] STACK OVERFLOW in task: %s\r\n", pcTaskName);
    while (1);
}

/**
  * @brief  内存分配失败钩子（configUSE_MALLOC_FAILED_HOOK = 1）
  * @note   建任务/队列/mutex 时 heap 不够会走到这里。看到它就该加大 configTOTAL_HEAP_SIZE。
  */
void vApplicationMallocFailedHook(void)
{
    printf("\r\n[FATAL] MALLOC FAILED (FreeRTOS heap exhausted)\r\n");
    while (1);
}

/**
  * @brief  USART1 接收中断：收到字节直接回显（ISR 三原则 RTOS 版）
  * @note   回显用 USART1_SendByte（阻塞等 TXE，约 1 字节时间）在 ISR 里可接受；
  *         绝不在 ISR 里 printf（长 ISR + 互斥量会死锁）。
  */
void USART1_IRQHandler(void)
{
    if (USART_GetITStatus(DEBUG_USARTx, USART_IT_RXNE) != RESET)
    {
        uint8_t ch = (uint8_t)USART_ReceiveData(DEBUG_USARTx);   /* 读 DR 自动清 RXNE */
        USART1_SendByte(ch);                                      /* 原样回显 */
    }
}

/** KEY1：PA0 -> EXTI0，发队列给 Key_Task（ISR 只做这一件事） */
void EXTI0_IRQHandler(void)
{
    BaseType_t xHigherPriorityTaskWoken = pdFALSE;
    KeyMsg_t msg;

    if (EXTI_GetITStatus(KEY1_INT_EXTI_LINE) != RESET)
    {
        msg.key_code = 1;
        xQueueSendFromISR(g_key_queue, &msg, &xHigherPriorityTaskWoken);
        EXTI_ClearITPendingBit(KEY1_INT_EXTI_LINE);
        portYIELD_FROM_ISR(xHigherPriorityTaskWoken);
    }
}

/** KEY2：PC13 -> EXTI13，发队列给 Key_Task */
void EXTI15_10_IRQHandler(void)
{
    BaseType_t xHigherPriorityTaskWoken = pdFALSE;
    KeyMsg_t msg;

    if (EXTI_GetITStatus(KEY2_INT_EXTI_LINE) != RESET)
    {
        msg.key_code = 2;
        xQueueSendFromISR(g_key_queue, &msg, &xHigherPriorityTaskWoken);
        EXTI_ClearITPendingBit(KEY2_INT_EXTI_LINE);
        portYIELD_FROM_ISR(xHigherPriorityTaskWoken);
    }
}

/**
  * @brief  主函数：极简入口（RTOS 标准范式）
  */
int main(void)
{
    BaseType_t xReturn = pdPASS;

    BSP_Init();

    printf("\r\n==== Task12 MPU6050 raw data monitor ====\r\n");
    printf("BUILD: " __DATE__ " " __TIME__ " (RECOVER 240x320)\r\n");
    printf("7 tasks: LED / Beep / Key / Uart / DHT11 / GUI / IMU\r\n");
    printf("LCD: ILI9341 240x320 via FSMC, STemWin v5.22 OS lib\r\n");
    printf("IMU: MPU6050 on PB6(SCL)/PB7(SDA), 100Hz + 6-axis raw data\r\n");

    /* 建启动任务：它在临界区里创建其余 6 个任务，然后自删 */
    xReturn = xTaskCreate((TaskFunction_t)AppTaskCreate,
                          (const char *)"AppTaskCreate",
                          (uint16_t)512,
                          (void *)NULL,
                          (UBaseType_t)1,
                          (TaskHandle_t *)&AppTaskCreate_Handle);

    if (pdPASS == xReturn)
    {
        vTaskStartScheduler();   /* 启动调度器——成功后永不返回 */
    }

    /* 走到这里说明堆不够、连 Idle Task 都建不起来 */
    printf("ERROR: vTaskStartScheduler() failed (heap exhausted)\r\n");
    while (1);
}

/**
  * @brief  启动任务：集中创建通信对象和 5 个业务任务，然后自删
  * @note   【临界区】taskENTER_CRITICAL/EXIT 包住创建过程，防止中途被调度打乱；
  *         创建完 vTaskDelete(NULL) 释放自身栈，不浪费内存。
  */
static void AppTaskCreate(void *pvParameters)
{
    BaseType_t xReturn = pdPASS;

    (void)pvParameters;

    taskENTER_CRITICAL();

    /* ① 创建队列：长度 8，元素大小分别是各自结构体 */
    g_key_queue  = xQueueCreate(8, sizeof(KeyMsg_t));
    g_dht_queue  = xQueueCreate(8, sizeof(DhtMsg_t));
    g_beep_queue = xQueueCreate(4, sizeof(BeepMsg_t));
    g_gui_queue  = xQueueCreate(8, sizeof(GuiMsg_t));   /* Task10: GUI 单一消费者 */
    g_imu_queue  = xQueueCreate(4, sizeof(ImuMsg_t));   /* Task12: 200ms 一条，4 条够缓冲 */

    /* ② 创建互斥量：保护 printf 共享资源 */
    g_printf_mutex = xSemaphoreCreateMutex();

    /* ③ 创建 7 个业务任务（前 6 个与任务11 完全一致，末尾追加 IMU）
       注意：必须逐个判断 pdPASS。用 xReturn &= xTaskCreate(...) 是错的——
       xTaskCreate 失败返回 -1，1 & -1 仍为 1，会把失败伪装成成功。 */
    if (xTaskCreate(LED_Task,   "LED",   TASK_STACK_LED,   NULL, TASK_PRIO_LED,   NULL) != pdPASS) xReturn = pdFAIL;
    if (xTaskCreate(Beep_Task,  "Beep",  TASK_STACK_BEEP,  NULL, TASK_PRIO_BEEP,  NULL) != pdPASS) xReturn = pdFAIL;
    if (xTaskCreate(Key_Task,   "Key",   TASK_STACK_KEY,   NULL, TASK_PRIO_KEY,   NULL) != pdPASS) xReturn = pdFAIL;
    if (xTaskCreate(Uart_Task,  "Uart",  TASK_STACK_UART,  NULL, TASK_PRIO_UART,  NULL) != pdPASS) xReturn = pdFAIL;
    if (xTaskCreate(DHT11_Task, "DHT11", TASK_STACK_DHT11, NULL, TASK_PRIO_DHT11, NULL) != pdPASS) xReturn = pdFAIL;
    if (xTaskCreate(GUI_Task,   "GUI",   TASK_STACK_GUI,   NULL, TASK_PRIO_GUI,   NULL) != pdPASS) xReturn = pdFAIL;
    if (xTaskCreate(IMU_Task,   "IMU",   TASK_STACK_IMU,   NULL, TASK_PRIO_IMU,   NULL) != pdPASS) xReturn = pdFAIL;

    if (pdPASS == xReturn)
        printf("All 7 tasks created.\r\n");
    else
        printf("ERROR: some task creation failed (heap low)\r\n");

    /* ④ 先退出临界区，再自删。
       ★ 关键顺序：vTaskDelete() 删除自己后永不返回，若把 taskEXIT_CRITICAL()
         写在它后面，将永远执行不到 → 临界区嵌套计数不归零 → PendSV/SysTick
         被永久屏蔽 → 调度器冻死、所有任务停摆。 */
    taskEXIT_CRITICAL();

    vTaskDelete(NULL);
}

/**
  * @brief  板级硬件初始化：调度器启动前一次性完成，避免多任务竞争初始化
  * @note    【DWT 延时初始化】必须在调度器启动前调用 Delay_Init()——
  *          它只使能内核计数器，不碰 SysTick，与 RTOS 无冲突。
  */
static void BSP_Init(void)
{
    /* ★ STemWin 库自检：必须在 GUI_Init() 前开 CRC 时钟，否则库卡死 */
    RCC_AHBPeriphClockCmd(RCC_AHBPeriph_CRC, ENABLE);

    USART1_Config();      /* 内含 NVIC 分组4 + 抢占6（满足 FromISR 约束） */
    EXTI_Key_Config();    /* 两个按键中断，同为抢占6 */
    LED_GPIO_Config();
    BEEP_GPIO_Config();
    DHT11_Init();

    BSP_I2C_Init();       /* ★ Task12：PB6/PB7 配成开漏输出，并补一个停止位复位总线 */
    BSP_I2C_ScanBus();   /* Power-on bus scan: 0x50 EEPROM / 0x68 MPU6050 */
    Delay_Init();         /* ★ DWT->CYCCNT 使能，供 DHT11 的 us 时序使用 */

    Touch_Init();         /* ★ XPT2046 模拟 SPI 引脚；必须在 Delay_Init 之后（驱动用 Delay_us） */
}
