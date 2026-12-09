/**
  ******************************************************************************
  * @file    app_config.c
  * @brief   全局队列/互斥量句柄定义
  * @note    集中在一处定义、头文件 extern 声明——多任务共享对象管理规范。
  ******************************************************************************
  */
#include "app_config.h"

QueueHandle_t  g_key_queue  = NULL;
QueueHandle_t  g_dht_queue  = NULL;
QueueHandle_t  g_beep_queue = NULL;
QueueHandle_t  g_imu_queue  = NULL;      /* Task12: IMU_Task -> GUI_Task */
SemaphoreHandle_t g_printf_mutex = NULL;
