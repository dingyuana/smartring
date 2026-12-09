/**
  ******************************************************************************
  * @file    app_gui.c
  * @brief   Task12 · emWin 手环界面（三页：主界面 / 运动页 / 关于页）
  * @note    【相比任务11 的变化】
  *          ① 页面从 2 页扩到 3 页，s_page 取值 0/1/2 循环；
  *          ② 主界面增加"步数"一行；
  *          ③ 新增运动页：三轴加速度 / 三轴陀螺仪 / 芯片温度 / 步数；
  *          ④ 数据源多了一路：g_imu_queue（IMU_Task 每 200ms 送一条）。
  *
  *          【为什么仍然不用 emWin 的 BUTTON 控件】
  *          当前是"每 200ms 全屏清一次再重画"的直接绘制架构，没有 WM 窗口。
  *          控件会被 GUI_Clear 擦掉、或自己重绘盖住文字。
  *          用矩形热点判断与现有架构完全兼容，逻辑一眼看穿。
  *
  *          【温度为什么用整数算】
  *          F103 没有 FPU，%f 打印会拉进一大坨浮点库代码。
  *          t10 = raw*10/340 + 365，单位 0.1℃，纯整数，误差 <0.05℃。
  ******************************************************************************
  */
#include "app_config.h"
#include "GUI.h"
#include "bsp_ili9341_lcd.h"
#include "bsp_touch.h"
#include <stdio.h>

/* 队列句柄：由 AppTaskCreate 创建 */
QueueHandle_t g_gui_queue = NULL;

/* ---------- 界面私有状态（只被 GUI_Task 访问，无需加锁） ---------- */
static uint8_t  s_page = 0;          /* 0=主界面 1=运动页 2=关于页 */
static uint8_t  s_temp = 0;
static uint8_t  s_humi = 0;
static uint8_t  s_err  = 0;          /* 最近一次 DHT11 错误码，0=正常 */
static uint32_t s_tick_start = 0;
static uint8_t  s_touch_down = 0;    /* 触摸边沿检测 */

/* ---------- IMU 最新值 ---------- */
static int16_t  s_acc[3]     = {0, 0, 0};
static int16_t  s_gyro[3]    = {0, 0, 0};
static int16_t  s_imu_temp   = 0;    /* 原始码值 */
static uint16_t s_steps      = 0;    /* Task13：累计步数 */
static uint8_t  s_imu_ok     = 0;    /* 0 = 没检测到 MPU6050 */
static uint8_t  s_imu_seen   = 0;    /* 是否收到过 IMU 消息：区分"还没初始化完"和"初始化失败" */

/* ---------- 两个"按钮"的热点矩形（竖屏 240x320：底部左右并排，位置三页统一） ----------
   ★ 屏的 emWin 逻辑分辨率是 240(宽) x 320(高)，横屏坐标 x=310 会被裁掉，
     这正是之前"Motion >"只露出 "Mo" 的原因。按钮全部压进 x<240，放到底部。 */
#define BTN_L_X0    10
#define BTN_L_Y0   270
#define BTN_L_X1   112
#define BTN_L_Y1   307

#define BTN_R_X0   128
#define BTN_R_Y0   270
#define BTN_R_X1   230
#define BTN_R_Y1   307

#define PAGE_MAIN    0
#define PAGE_MOTION  1
#define PAGE_ABOUT   2
#define PAGE_COUNT   3

/** 画一个"按钮"：填充矩形 + 边框 + 居中文字 */
static void GUI_DrawButton(int x0, int y0, int x1, int y1, const char *text)
{
    GUI_SetColor(GUI_DARKGRAY);
    GUI_FillRect(x0, y0, x1, y1);
    GUI_SetColor(GUI_WHITE);
    GUI_DrawRect(x0, y0, x1, y1);
    GUI_DispStringHCenterAt(text, (x0 + x1) / 2, (y0 + y1) / 2 - 8);
}

/** 把温度原始码值格式化成 "28.5 C" */
static void gui_format_imu_temp(char *buf, int buf_len)
{
    int32_t t10 = ((int32_t)s_imu_temp * 10) / 340 + 365;   /* 单位 0.1℃ */
    int     ti  = t10 / 10;
    int     tf  = t10 % 10;

    if (tf < 0) tf = -tf;
    snprintf(buf, (size_t)buf_len, "%d.%d C", ti, tf);
}

/** 画主界面：标题 + 温湿度 + 步数 + 运行秒数 + 状态 + 下一页按钮 */
static void GUI_DrawMainPage(uint32_t run_sec)
{
    GUI_SetBkColor(GUI_BLACK);
    GUI_Clear();

    GUI_SetColor(GUI_WHITE);
    GUI_SetFont(&GUI_Font16_ASCII);
    GUI_DispStringAt("Smart Band - Task13", 8, 6);

    GUI_SetFont(&GUI_Font8x16);

    GUI_SetColor(GUI_CYAN);
    GUI_DispStringAt("Temp : ", 10, 40);
    GUI_SetColor(GUI_YELLOW);
    GUI_DispDecAt((int)s_temp, 90, 40, 3);
    GUI_DispStringAt(" C", 125, 40);

    GUI_SetColor(GUI_CYAN);
    GUI_DispStringAt("Humi : ", 10, 64);
    GUI_SetColor(GUI_YELLOW);
    GUI_DispDecAt((int)s_humi, 90, 64, 3);
    GUI_DispStringAt(" %", 125, 64);

    GUI_SetColor(GUI_WHITE);
    GUI_DispStringAt("Steps: ", 10, 88);
    GUI_SetColor(GUI_GREEN);
    GUI_DispDecAt((int)s_steps, 90, 88, 5);

    GUI_SetColor(GUI_GREEN);
    GUI_DispStringAt("Run  : ", 10, 112);
    GUI_DispDecAt((int)run_sec, 90, 112, 6);
    GUI_DispStringAt(" s", 150, 112);

    /* DHT11 状态 */
    if (s_err != 0)
    {
        GUI_SetColor(GUI_RED);
        GUI_DispStringAt("DHT11 err ", 10, 136);
        GUI_DispDecAt((int)s_err, 100, 136, 2);
    }
    else
    {
        GUI_SetColor(GUI_GREEN);
        GUI_DispStringAt("DHT11 OK", 10, 136);
    }

    /* MPU6050 状态 */
    if (s_imu_ok)
    {
        GUI_SetColor(GUI_GREEN);
        GUI_DispStringAt("MPU6050 OK", 10, 160);
    }
    else if (!s_imu_seen)
    {
        GUI_SetColor(GUI_YELLOW);
        GUI_DispStringAt("MPU6050 checking...", 10, 160);
    }
    else
    {
        GUI_SetColor(GUI_RED);
        GUI_DispStringAt("MPU6050 missing", 10, 160);
    }

    GUI_SetFont(&GUI_Font16_ASCII);
    GUI_DrawButton(BTN_R_X0, BTN_R_Y0, BTN_R_X1, BTN_R_Y1, "Motion >");
}

/** 画运动页：六轴 + 芯片温度 + 步数 */
static void GUI_DrawMotionPage(void)
{
    char buf[48];
    char tbuf[16];

    GUI_SetBkColor(GUI_BLACK);
    GUI_Clear();

    GUI_SetColor(GUI_WHITE);
    GUI_SetFont(&GUI_Font16_ASCII);
    GUI_DispStringAt("Motion", 8, 6);

    GUI_SetFont(&GUI_Font8x16);

    if (!s_imu_ok)
    {
        GUI_SetColor(s_imu_seen ? GUI_RED : GUI_YELLOW);
        GUI_DispStringAt(s_imu_seen ? "MPU6050 not detected" : "MPU6050 checking...", 10, 60);
        GUI_DispStringAt("Check PB6(SCL)/PB7(SDA)", 10, 86);
        GUI_SetFont(&GUI_Font16_ASCII);
        GUI_DrawButton(BTN_L_X0, BTN_L_Y0, BTN_L_X1, BTN_L_Y1, "< Back");
        return;
    }

    /* 加速度：原始码值，±2g 量程下 16384 = 1g */
    GUI_SetColor(GUI_CYAN);
    GUI_DispStringAt("Acc :", 8, 36);
    GUI_SetColor(GUI_YELLOW);
    snprintf(buf, sizeof(buf), "X%6d Y%6d Z%6d", (int)s_acc[0], (int)s_acc[1], (int)s_acc[2]);
    GUI_DispStringAt(buf, 60, 36);

    /* 陀螺仪：±2000dps 量程下 16.4 = 1°/s */
    GUI_SetColor(GUI_CYAN);
    GUI_DispStringAt("Gyro:", 8, 62);
    GUI_SetColor(GUI_YELLOW);
    snprintf(buf, sizeof(buf), "X%5d Y%5d Z%5d", (int)s_gyro[0], (int)s_gyro[1], (int)s_gyro[2]);
    GUI_DispStringAt(buf, 60, 62);

    /* 芯片温度 */
    gui_format_imu_temp(tbuf, sizeof(tbuf));
    GUI_SetColor(GUI_CYAN);
    GUI_DispStringAt("Temp:", 8, 88);
    GUI_SetColor(GUI_YELLOW);
    GUI_DispStringAt(tbuf, 60, 88);

    /* 步数 */
    GUI_SetColor(GUI_CYAN);
    GUI_DispStringAt("Step:", 8, 114);
    GUI_SetColor(GUI_GREEN);
    GUI_DispDecAt((int)s_steps, 60, 114, 5);

    /* 采样率提示 */
    GUI_SetColor(GUI_GRAY);
    GUI_DispStringAt("Sample 100Hz / 0.6s window", 8, 146);

    GUI_SetFont(&GUI_Font16_ASCII);
    GUI_DrawButton(BTN_L_X0, BTN_L_Y0, BTN_L_X1, BTN_L_Y1, "< Back");
    GUI_DrawButton(BTN_R_X0, BTN_R_Y0, BTN_R_X1, BTN_R_Y1, "About >");
}

/** 画关于页 */
static void GUI_DrawAboutPage(void)
{
    GUI_SetBkColor(GUI_BLUE);
    GUI_Clear();

    GUI_SetColor(GUI_WHITE);
    GUI_SetFont(&GUI_Font16_ASCII);
    GUI_DispStringAt("About", 8, 6);

    GUI_SetFont(&GUI_Font8x16);
    GUI_DispStringAt("STemWin v5.22", 10, 42);
    GUI_DispStringAt("ILI9341 240x320 FSMC", 10, 68);
    GUI_DispStringAt("XPT2046 touch", 10, 94);
    GUI_DispStringAt("MPU6050 I2C 100Hz", 10, 120);
    GUI_DispStringAt("FreeRTOS v9.0.0", 10, 146);

    GUI_SetFont(&GUI_Font16_ASCII);
    GUI_DrawButton(BTN_L_X0, BTN_L_Y0, BTN_L_X1, BTN_L_Y1, "< Back");
}

/** 翻页：+1 下一页，-1 上一页，循环 */
static void GUI_SwitchPage(int dir)
{
    s_page = (uint8_t)((s_page + PAGE_COUNT + dir) % PAGE_COUNT);
}

/**
  * @brief  触摸诊断叠加层：把链路每一级的结果画出来，定位"点了没反应"
  * @note   PEN=PENIRQ 电平（按下应为1）；CAL=当前是否用 FLASH 校准值；
  *         ADX/ADY=原始 12bit；X/Y=映射后的屏幕坐标。
  *         下方画一个跟随触点的小十字，手指按哪一眼可见落点。
  */
static void GUI_DrawTouchDiag(void)
{
    char buf[48];

    GUI_SetFont(&GUI_Font8x16);
    GUI_SetColor(GUI_MAGENTA);
    GUI_DispStringAt("[TOUCH DIAG]", 8, 184);

    snprintf(buf, sizeof(buf), "PEN:%d CAL:%d X:%3d Y:%3d",
             (int)g_td_pen, (int)g_td_cal, g_td_x, g_td_y);
    GUI_SetColor(g_td_pen ? GUI_GREEN : GUI_GRAY);
    GUI_DispStringAt(buf, 8, 204);

    snprintf(buf, sizeof(buf), "ADX:%4d ADY:%4d", (int)g_td_adx, (int)g_td_ady);
    GUI_SetColor(GUI_YELLOW);
    GUI_DispStringAt(buf, 8, 222);

    /* 触点十字：只在按下时画，跟随映射坐标 */
    if (g_td_pen)
    {
        GUI_SetColor(GUI_RED);
        GUI_DrawHLine(g_td_y, g_td_x - 6, g_td_x + 6);
        GUI_DrawVLine(g_td_x, g_td_y - 6, g_td_y + 6);
        GUI_DrawCircle(g_td_x, g_td_y, 4);
    }
}

/**
  * @brief  轮询触摸并处理"按下瞬间"
  * @note   必须做边沿检测：手指按住不放会每 50ms 翻一次页，屏幕疯狂闪烁。
  *         只有"这次按下 && 上次没按下"才算一次点击。
  *         主界面没有左按钮、关于页没有右按钮，所以按页面限制生效范围。
  */
static void GUI_PollTouch(void)
{
    int     x = 0, y = 0;
    uint8_t pressed = Touch_GetPoint(&x, &y);

    if (pressed && !s_touch_down)
    {
        s_touch_down = 1;

        if ((x >= BTN_L_X0) && (x <= BTN_L_X1) &&
            (y >= BTN_L_Y0) && (y <= BTN_L_Y1))
        {
            if (s_page != PAGE_MAIN)        /* 主界面没有"上一页" */
                GUI_SwitchPage(-1);
        }
        else if ((x >= BTN_R_X0) && (x <= BTN_R_X1) &&
                 (y >= BTN_R_Y0) && (y <= BTN_R_Y1))
        {
            if (s_page != PAGE_ABOUT)       /* 关于页没有"下一页" */
                GUI_SwitchPage(+1);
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
    ImuMsg_t imu;
    uint32_t run_sec;
    uint8_t  i;

    (void)pvParameters;

    /* ① 初始化 GUI（内部回调 LCD_X_Config -> LCD_X_INITCONTROLLER -> ILI9341_Init） */
    GUI_Init();

    /* ★★ 背光必须在 GUI_Init 之后开！
       ILI9341_GPIO_Config() 末尾有一句 GPIO_SetBits(PD12)（低电平有效=关背光），
       而 GUI_Init 会回调 ILI9341_Init() 再执行一次。写在前面会被重新关掉。 */
    LCD_BK_EN;

    /* ② 任务 11 之后不做【交互式校准流程】（不弹十字、不阻塞），上电直接进主界面。
       ★ 但这里要读 FLASH 里任务 11 已经存好的校准系数（Touch_LoadCal），
         否则 s_cal_valid 永远为 0，只能走兜底端点——若兜底跟这块屏对不上，
         触点就会落到屏幕外，表现就是"触摸没反应"。
         读已存校准值 ≠ 做校准，不违反项目约定；KEY1/KEY2 仍是备份通道。
         ★ FLASH 万一被擦掉读不到，bsp_touch.c 的兜底已固化 task11 实测端点，
           映射结果与加载校准值时一致，所以两条分支都准。 */
    if (Touch_LoadCal())
        printf("[TOUCH] cal loaded from flash\r\n");
    else
        printf("[TOUCH] no cal in flash, use built-in endpoints\r\n");

    s_tick_start = xTaskGetTickCount();

    /* ③ 画第一屏 */
    GUI_DrawMainPage(0);

    while (1)
    {
        /* ④ 非阻塞收消息：温湿度 + 按键（g_gui_queue） */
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
                GUI_SwitchPage(+1);
            }
        }

        /* ⑤ 非阻塞收 IMU 消息（队列里可能积了 1~2 条，取最新的） */
        while (xQueueReceive(g_imu_queue, &imu, 0) == pdTRUE)
        {
            s_acc[0]   = imu.acc[0];
            s_acc[1]   = imu.acc[1];
            s_acc[2]   = imu.acc[2];
            s_gyro[0]  = imu.gyro[0];
            s_gyro[1]  = imu.gyro[1];
            s_gyro[2]  = imu.gyro[2];
            s_imu_temp = imu.temp_raw;
            s_steps    = imu.steps;
            s_imu_ok   = imu.ok;
            s_imu_seen = 1;
        }

        /* ⑥ 200ms 一帧：拆成 4 个 50ms，每 50ms 轮询一次触摸。
              这样点击响应最坏 50ms，人感觉不到延迟。 */
        for (i = 0; i < 4; i++)
        {
            GUI_PollTouch();
            GUI_Delay(50);          /* GUI_Delay 走 vTaskDelay，主动让出 CPU */
        }

        /* ⑦ 重画当前页 */
        run_sec = (xTaskGetTickCount() - s_tick_start) / 1000;

        switch (s_page)
        {
            case PAGE_MAIN:   GUI_DrawMainPage(run_sec); break;
            case PAGE_MOTION: GUI_DrawMotionPage();      break;
            default:          GUI_DrawAboutPage();       break;
        }

        /* ⑧ 触摸诊断叠加层：刷新链路数据并画到屏幕上（三页都能看到） */
        Touch_DiagPoll();
        GUI_DrawTouchDiag();
    }
}
