#ifndef __APP_CONFIG_H
#define __APP_CONFIG_H

#include "stm32f10x.h"
#include <stdio.h>
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "semphr.h"
#include "bsp_dht11.h"

/* ---------------------------------------------------------------------------
 * 任务 9：FreeRTOS 多任务的「通信总线」集中声明
 * ---------------------------------------------------------------------------
 * 三种同步机制各司其职（本任务教学核心）：
 *   ① 队列 queue    —— ISR→任务、任务→任务 传递数据（带缓冲、线程安全）
 *   ② 互斥量 mutex  —— 保护 printf 这个共享资源，防多任务输出串味
 *   ③ 任务通知/全局 —— 简单状态（本工程用队列统一，便于教学观察）
 * ------------------------------------------------------------------------- */

/** 按键消息：ISR 发送，Key_Task 接收（KEY1=1 / KEY2=2） */
typedef struct
{
    uint8_t key_code;
} KeyMsg_t;

/** 温湿度消息：DHT11_Task 发送，Uart_Task 接收后 printf 上报 */
typedef struct
{
    uint8_t result;              /* DHT11_OK 或错误码 */
    DHT11_Data_TypeDef data;     /* 温湿度数据 */
} DhtMsg_t;

/** 蜂鸣器控制消息：Key_Task 发送，Beep_Task 接收（0=关 1=开） */
typedef struct
{
    uint8_t beep_on;
} BeepMsg_t;

/** Task10 新增：GUI 消息。type=0 温湿度(type0)，type=1 按键(type1) */
typedef struct
{
    uint8_t type;                /* 0=DHT11, 1=KEY */
    uint8_t value;               /* DHT: result; KEY: key_code */
    DHT11_Data_TypeDef data;     /* 仅 DHT 有效 */
} GuiMsg_t;

/** Task12 新增：IMU 数据消息。IMU_Task 发送，GUI_Task 接收 */
typedef struct
{
    int16_t  acc[3];             /* 加速度原始码值 ±2g / 16384 */
    int16_t  gyro[3];            /* 陀螺仪原始码值 ±2000dps / 16.4 */
    int16_t  temp_raw;           /* 温度原始码值（/340 + 36.53 = ℃） */
    uint16_t steps;              /* Task13：累计步数 */
    uint8_t  ok;                 /* 1=本次读取正常 */
} ImuMsg_t;

/* 队列/互斥量句柄（在 AppTaskCreate 里创建，全局可见） */
extern QueueHandle_t  g_key_queue;
extern QueueHandle_t  g_dht_queue;
extern QueueHandle_t  g_beep_queue;
extern QueueHandle_t  g_gui_queue;          /* Task10 新增：给 GUI 任务 */
extern QueueHandle_t  g_imu_queue;          /* Task12 新增：IMU→GUI */
extern SemaphoreHandle_t g_printf_mutex;

/* 任务入口函数声明 */
void LED_Task(void *pvParameters);
void Beep_Task(void *pvParameters);
void Key_Task(void *pvParameters);
void Uart_Task(void *pvParameters);
void DHT11_Task(void *pvParameters);
void GUI_Task(void *pvParameters);
void IMU_Task(void *pvParameters);

/* 栈深度（单位：字 Word，1 字 = 4 字节） */
#define TASK_STACK_GUI      1024   /* emWin 调用链较深，2KB 偏紧，给到 4KB */
#define TASK_STACK_LED      256
#define TASK_STACK_BEEP     128
#define TASK_STACK_KEY      256
#define TASK_STACK_UART     256
#define TASK_STACK_DHT11    256
#define TASK_STACK_IMU      256    /* Task12：纯数值计算，1KB 够 */

/* 任务优先级：数值越大越高（FreeRTOS 规则，与 uCOS 相反） */
#define TASK_PRIO_LED       2
#define TASK_PRIO_BEEP      2
#define TASK_PRIO_KEY       3
#define TASK_PRIO_UART      3
#define TASK_PRIO_DHT11     2
#define TASK_PRIO_GUI       2
#define TASK_PRIO_IMU       3      /* Task12：100Hz 采样，优先级要够，否则会被 GUI 拖慢 */

#endif /* __APP_CONFIG_H */
