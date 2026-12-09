/**
  ******************************************************************************
  * @file    app_gui.c
  * @brief   Task11 · emWin 手环主界面 + 触摸输入
  * @note    【任务11 新增】
  *          ① 上电先读 FLASH 里的触摸校准系数；没有就跑一次两点校准
  *          ② 主界面/关于页各有一个"按钮"，用手指点它切页
  *          ③ KEY1/KEY2 仍然可以切页，作为触摸失灵时的备份通道
  *
  *          【为什么按钮不用 emWin 的 BUTTON 控件】
  *          当前界面是"直接绘制"架构：每 200ms 全屏清一次再重画，没有创建
  *          WM 窗口。此时放 BUTTON 控件会出现"控件被 GUI_Clear 擦掉"或
  *          "控件自己重绘盖住文字"的冲突。
  *          用矩形热点判断，与现有架构完全兼容，逻辑一眼看穿：
  *              触点落在矩形内 == 按了这个按钮
  *          等以后改成 WM 窗口式界面，再换真控件不迟。
  ******************************************************************************
  */
#include "app_config.h"
#include "GUI.h"
#include "bsp_ili9341_lcd.h"
#include "bsp_touch.h"

/* 队列句柄：由 AppTaskCreate 创建 */
QueueHandle_t g_gui_queue = NULL;

/* 界面私有状态（只被 GUI_Task 访问，无需加锁） */
static uint8_t  s_page = 0;          /* 0=主界面 1=关于页 */
static uint8_t  s_temp = 0;
static uint8_t  s_humi = 0;
static uint8_t  s_err  = 0;          /* 最近一次 DHT11 错误码，0=正常 */
static uint32_t s_tick_start = 0;    /* 运行起点 tick */
static uint8_t  s_touch_down = 0;    /* 上一次触摸是否按下（做边沿检测） */

/* 两个按钮的热点矩形（竖屏 240x320：底部左右并排，x 全压进 240） */
#define BTN_MAIN_X0   128
#define BTN_MAIN_Y0   270
#define BTN_MAIN_X1   230
#define BTN_MAIN_Y1   307

#define BTN_BACK_X0    10
#define BTN_BACK_Y0   270
#define BTN_BACK_X1   112
#define BTN_BACK_Y1   307

/** 画一个"按钮"：填充矩形 + 边框 + 居中文字 */
static void GUI_DrawButton(int x0, int y0, int x1, int y1, const char *text)
{
    GUI_SetColor(GUI_DARKGRAY);
    GUI_FillRect(x0, y0, x1, y1);
    GUI_SetColor(GUI_WHITE);
    GUI_DrawRect(x0, y0, x1, y1);
    GUI_DispStringHCenterAt(text, (x0 + x1) / 2, (y0 + y1) / 2 - 8);
}

/** 画主界面：标题 + 温湿度 + 运行秒数 + 切页按钮 */
static void GUI_DrawMainPage(uint32_t run_sec)
{
    GUI_SetBkColor(GUI_BLACK);
    GUI_Clear();

    GUI_SetColor(GUI_WHITE);
    GUI_SetFont(&GUI_Font16_ASCII);
    GUI_DispStringAt("Smart Band - Task11", 10, 10);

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

    GUI_SetFont(&GUI_Font16_ASCII);
    GUI_DrawButton(BTN_MAIN_X0, BTN_MAIN_Y0, BTN_MAIN_X1, BTN_MAIN_Y1, "About >");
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
    GUI_DispStringAt("XPT2046 touch", 10, 110);
    GUI_DispStringAt("FreeRTOS v9.0.0", 10, 140);

    GUI_SetFont(&GUI_Font16_ASCII);
    GUI_DrawButton(BTN_BACK_X0, BTN_BACK_Y0, BTN_BACK_X1, BTN_BACK_Y1, "< Back");
}

/**
  * @brief  轮询触摸并处理"按下瞬间"
  * @note   必须做边沿检测：不加判断的话，手指按住不放会每 50ms 翻一次页，
  *         屏幕疯狂闪烁。只有"这次按下 && 上次没按下"才算一次点击。
  */
static void GUI_PollTouch(void)
{
    int     x = 0, y = 0;
    uint8_t pressed = Touch_GetPoint(&x, &y);

    if (pressed && !s_touch_down)
    {
        s_touch_down = 1;

        if (s_page == 0)
        {
            if (x >= BTN_MAIN_X0 && x <= BTN_MAIN_X1 &&
                y >= BTN_MAIN_Y0 && y <= BTN_MAIN_Y1)
            {
                s_page = 1;
            }
        }
        else
        {
            if (x >= BTN_BACK_X0 && x <= BTN_BACK_X1 &&
                y >= BTN_BACK_Y0 && y <= BTN_BACK_Y1)
            {
                s_page = 0;
            }
        }
    }
    else if (!pressed)
    {
        s_touch_down = 0;
    }
}

void GUI_Task(void *pvParameters)
{
    GuiMsg_t msg;
    uint32_t run_sec;
    uint8_t  i;

    (void)pvParameters;

    /* ① 初始化 GUI（内部回调 LCD_X_Config -> LCD_X_INITCONTROLLER -> ILI9341_Init） */
    GUI_Init();

    /* ★★ 背光必须在 GUI_Init 之后开！
       ILI9341_GPIO_Config() 末尾有一句 GPIO_SetBits(PD12)（低电平有效=关背光），
       而 GUI_Init 会回调 ILI9341_Init() 再执行一次。写在前面会被重新关掉。 */
    LCD_BK_EN;

    /* ② 触摸校准：FLASH 里有就直接用，没有就现场校一次 */
    if (!Touch_LoadCal())
    {
        GUI_SetBkColor(GUI_BLACK);
        GUI_Clear();
        GUI_SetColor(GUI_WHITE);
        GUI_SetFont(&GUI_Font16_ASCII);
        GUI_DispStringHCenterAt("No touch calibration", 120, 80);
        GUI_DispStringHCenterAt("Touch 2 crosses to calibrate", 120, 105);
        GUI_Delay(1500);

        Touch_Calibrate();      /* 完成后自动写 FLASH */

        if (!Touch_LoadCal())
        {
            GUI_SetBkColor(GUI_BLACK);
            GUI_Clear();
            GUI_SetColor(GUI_RED);
            GUI_DispStringHCenterAt("Calibration FAILED", 120, 100);
            GUI_DispStringHCenterAt("KEY1/KEY2 still work", 120, 125);
            GUI_Delay(2000);
        }
    }
    else
    {
        printf("[TOUCH] calibration loaded from flash\r\n");
    }

    s_tick_start = xTaskGetTickCount();

    /* ③ 画第一屏 */
    GUI_DrawMainPage(0);

    while (1)
    {
        /* ④ 非阻塞收消息：温湿度 + 按键都从同一队列来 */
        while (xQueueReceive(g_gui_queue, &msg, 0) == pdTRUE)
        {
            if (msg.type == 0)       /* DHT11 数据 */
            {
                s_err  = msg.value;
                s_temp = msg.data.temp_int;
                s_humi = msg.data.humi_int;
            }
            else if (msg.type == 1)  /* 按键：切页（触摸失灵的备份通道） */
            {
                s_page = s_page ? 0 : 1;
            }
        }

        /* ⑤ 200ms 一帧：拆成 4 个 50ms，每 50ms 轮询一次触摸。
              这样点击响应最坏 50ms，人感觉不到延迟；
              如果只写一句 GUI_Delay(200)，快速点一下可能整帧都被跳过。 */
        for (i = 0; i < 4; i++)
        {
            GUI_PollTouch();
            GUI_Delay(50);          /* GUI_Delay 走 vTaskDelay，主动让出 CPU */
        }

        /* ⑥ 重画当前页（Run 秒数、温湿度都在这里刷新） */
        run_sec = (xTaskGetTickCount() - s_tick_start) / 1000;
        if (s_page == 0)
            GUI_DrawMainPage(run_sec);
        else
            GUI_DrawAboutPage();

        /* ⑦ 触摸诊断叠加层：刷新链路数据并画到屏幕上（两页都能看到） */
        Touch_DiagPoll();
        Touch_DrawDiag(4, 180);
    }
}
