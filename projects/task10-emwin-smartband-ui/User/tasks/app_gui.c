/**
  ******************************************************************************
  * @file    app_gui.c
  * @brief   Task10 · emWin 手环主界面任务
  * @note    【为什么 GUI 独占】emWin OS 版库自带 GUI_X_FreeRTOS.c 的 Lock/Unlock，
  *          理论上多任务都能调 GUI API；但本课程刻意只让 GUI_Task 一个任务碰 GUI，
  *          其余任务通过 g_gui_queue 送数据。这样界面刷新是单线程顺序的，
  *          避免"半屏新旧混杂"，也让学生看清"生产者-消费者"边界。
  * @note    【GUI_Init 位置】必须在调度器启动后、GUI_Task 开头调用：
  *          GUI_X_InitOS() 内部会 xSemaphoreCreateMutex()，
  *          GUI_X_Delay()  内部会 vTaskDelay()——二者都要求调度器已运行。
  * @note    【CRC 时钟】STemWin 库有 ST 芯片校验；RCC_AHBPeriph_CRC 必须在
  *          GUI_Init() 之前打开，否则库自检失败卡死。放在 BSP_Init() 里完成。
  ******************************************************************************
  */
#include "app_config.h"
#include "GUI.h"
#include "bsp_ili9341_lcd.h"

/* 队列句柄：由 AppTaskCreate 创建 */
QueueHandle_t g_gui_queue = NULL;

/* 界面私有状态（只被 GUI_Task 访问，无需加锁） */
static uint8_t  s_page = 0;          /* 0=主界面 1=关于页 */
static uint8_t  s_temp = 0;
static uint8_t  s_humi = 0;
static uint8_t  s_err  = 0;          /* 最近一次 DHT11 错误码，0=正常 */
static uint32_t s_tick_start = 0;    /* 运行起点 tick */

/** 画主界面：标题 + 温湿度 + 运行秒数 */
static void GUI_DrawMainPage(uint32_t run_sec)
{
    GUI_SetBkColor(GUI_BLACK);
    GUI_Clear();

    GUI_SetColor(GUI_WHITE);
    GUI_SetFont(&GUI_Font16_ASCII);
    GUI_DispStringAt("Smart Band - Task10", 10, 10);

    GUI_SetFont(&GUI_Font8x16);
    GUI_SetColor(GUI_CYAN);
    GUI_DispStringAt("Temp : ", 10, 50);
    GUI_SetColor(GUI_YELLOW);
    GUI_DispDecAt((int)s_temp, 90, 50, 3);
    GUI_DispStringAt(" C", 125, 50);

    GUI_SetColor(GUI_CYAN);
    GUI_DispStringAt("Humi : ", 10, 80);
    GUI_SetColor(GUI_YELLOW);
    GUI_DispDecAt((int)s_humi, 90, 80, 3);
    GUI_DispStringAt(" %", 125, 80);

    GUI_SetColor(GUI_GREEN);
    GUI_DispStringAt("Run  : ", 10, 110);
    GUI_DispDecAt((int)run_sec, 90, 110, 6);
    GUI_DispStringAt(" s", 150, 110);

    if (s_err != 0)
    {
        GUI_SetColor(GUI_RED);
        GUI_DispStringAt("DHT11 err", 10, 150);
        GUI_DispDecAt((int)s_err, 100, 150, 2);
    }
    else
    {
        GUI_SetColor(GUI_GREEN);
        GUI_DispStringAt("Sensor OK", 10, 150);
    }

    GUI_SetColor(GUI_WHITE);
    GUI_DispStringAt("KEY1/KEY2: switch page", 10, 200);
}

/** 画关于页 */
static void GUI_DrawAboutPage(void)
{
    GUI_SetBkColor(GUI_BLUE);
    GUI_Clear();

    GUI_SetColor(GUI_WHITE);
    GUI_SetFont(&GUI_Font16_ASCII);
    GUI_DispStringAt("About", 10, 10);

    GUI_SetFont(&GUI_Font8x16);
    GUI_DispStringAt("STemWin v5.22", 10, 50);
    GUI_DispStringAt("ILI9341 240x320", 10, 80);
    GUI_DispStringAt("FreeRTOS v9.0.0", 10, 110);
    GUI_DispStringAt("6 tasks running", 10, 140);
    GUI_DispStringAt("KEY1/KEY2: back", 10, 200);
}

void GUI_Task(void *pvParameters)
{
    GuiMsg_t msg;
    uint32_t run_sec;

    (void)pvParameters;


    /* ① 初始化 GUI（内部回调顺序：GUI_X_Config -> LCD_X_Config ->
          LCD_X_DisplayDriver(LCD_X_INITCONTROLLER) -> ILI9341_Init） */
    GUI_Init();

    /* ★★ 背光必须放在 GUI_Init 之后！
       原因：GUI_Init 会回调 ILI9341_Init() -> ILI9341_GPIO_Config()，而该函数
       末尾有一句 GPIO_SetBits(PD12)（低电平有效，SetBits 就是"关背光"）。
       若把 LCD_BK_EN 写在 GUI_Init 之前，会先亮后被重新初始化关掉，
       表现就是"内容画进去了但屏幕全黑"，极易误判成显示驱动没工作。 */
    LCD_BK_EN;

    s_tick_start = xTaskGetTickCount();

    GUI_DrawMainPage(0);

    while (1)
    {
        /* ② 非阻塞收消息：温湿度 + 按键都从同一队列来 */
        while (xQueueReceive(g_gui_queue, &msg, 0) == pdTRUE)
        {
            if (msg.type == 0)       /* DHT11 数据 */
            {
                s_err  = msg.value;
                s_temp = msg.data.temp_int;
                s_humi = msg.data.humi_int;
            }
            else if (msg.type == 1)  /* 按键：切页 */
            {
                s_page = s_page ? 0 : 1;
            }
        }

        /* ③ 200ms 刷新一次：emWin 的 GUI_Delay 走 GUI_X_Delay→vTaskDelay，
              主动让出 CPU 给其余 5 个任务，不是空循环死等。 */
        run_sec = (xTaskGetTickCount() - s_tick_start) / 1000;
        if (s_page == 0)
            GUI_DrawMainPage(run_sec);
        else
            GUI_DrawAboutPage();

        GUI_Delay(200);
    }
}
