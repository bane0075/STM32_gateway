/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * File Name          : freertos.c
  * Description        : Code for freertos applications
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2026 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software component, it is provided AS-IS.
  *
  ******************************************************************************
  */
/* USER CODE END Header */

/* Includes ------------------------------------------------------------------*/
#include "FreeRTOS.h"
#include "task.h"
#include "main.h"
#include "cmsis_os.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "app_sensor.h"
#include "app_menu.h"
#include "app_display.h"
#include "app_flash.h"
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
/* USER CODE BEGIN Variables */
/* 全局变量已迁移到各模块:
 *   sensor_temp_raw, sensor_humid_raw, sensor_status, diag_*  → app_sensor.c
 *   menu_state, menu_item, menu_sub              → app_menu.c
 *   alarm_active, alarm_mode                     → app_alert.c
 *   thresh_*, hysteresis_*                       → app_threshold.c
 *   disp_*                                       → app_display.c
 */
/* USER CODE END Variables */
osThreadId SensorTaskHandle;
osThreadId DisplayTaskHandle;
osThreadId EncoderTaskHandle;
osMessageQId SensorDataQueueHandle;
osMessageQId MenuStateQueueHandle;
osMessageQId AlarmStateQueueHandle;
osMutexId ThreshMutexHandle;
osSemaphoreId SensorDataSemHandle;
osSemaphoreId MenuStateSemHandle;
osSemaphoreId AlarmStateSemHandle;

/* Private function prototypes -----------------------------------------------*/
/* USER CODE BEGIN FunctionPrototypes */

/* USER CODE END FunctionPrototypes */

void StartSensorTask(void const * argument);
void StartDisplayTask(void const * argument);
void StartEncoderTask(void const * argument);

void MX_FREERTOS_Init(void); /* (MISRA C 2004 rule 8.1) */

/* GetIdleTaskMemory prototype (linked to static allocation support) */
void vApplicationGetIdleTaskMemory( StaticTask_t **ppxIdleTaskTCBBuffer, StackType_t **ppxIdleTaskStackBuffer, uint32_t *pulIdleTaskStackSize );

/* USER CODE BEGIN GET_IDLE_TASK_MEMORY */
static StaticTask_t xIdleTaskTCBBuffer;
static StackType_t xIdleStack[configMINIMAL_STACK_SIZE];

void vApplicationGetIdleTaskMemory( StaticTask_t **ppxIdleTaskTCBBuffer, StackType_t **ppxIdleTaskStackBuffer, uint32_t *pulIdleTaskStackSize )
{
  *ppxIdleTaskTCBBuffer = &xIdleTaskTCBBuffer;
  *ppxIdleTaskStackBuffer = &xIdleStack[0];
  *pulIdleTaskStackSize = configMINIMAL_STACK_SIZE;
}
/* USER CODE END GET_IDLE_TASK_MEMORY */

/**
  * @brief  FreeRTOS initialization
  * @param  None
  * @retval None
  */
void MX_FREERTOS_Init(void) {
  /* USER CODE BEGIN Init */
  /* USER CODE END Init */
  /* Create the mutex(es) */
  /* definition and creation of ThreshMutex */
  osMutexDef(ThreshMutex);
  ThreshMutexHandle = osMutexCreate(osMutex(ThreshMutex));

  /* USER CODE BEGIN RTOS_MUTEX */
  /* add mutexes, ... */
  /* USER CODE END RTOS_MUTEX */

  /* Create the semaphores(s) */
  /* definition and creation of SensorDataSem */
  osSemaphoreDef(SensorDataSem);
  SensorDataSemHandle = osSemaphoreCreate(osSemaphore(SensorDataSem), 0);

  /* definition and creation of MenuStateSem */
  osSemaphoreDef(MenuStateSem);
  MenuStateSemHandle = osSemaphoreCreate(osSemaphore(MenuStateSem), 0);

  /* definition and creation of AlarmStateSem */
  osSemaphoreDef(AlarmStateSem);
  AlarmStateSemHandle = osSemaphoreCreate(osSemaphore(AlarmStateSem), 0);

  /* USER CODE BEGIN RTOS_SEMAPHORES */
  /* add semaphores, ... */
  /* USER CODE END RTOS_SEMAPHORES */

  /* USER CODE BEGIN RTOS_TIMERS */
  /* start timers, add new ones, ... */
  /* USER CODE END RTOS_TIMERS */

  /* Create the queue(s) */
  /* definition and creation of SensorDataQueue */
  osMessageQDef(SensorDataQueue, 2, 12);
  SensorDataQueueHandle = osMessageCreate(osMessageQ(SensorDataQueue), NULL);

  /* definition and creation of MenuStateQueue */
  osMessageQDef(MenuStateQueue, 2, 8);
  MenuStateQueueHandle = osMessageCreate(osMessageQ(MenuStateQueue), NULL);

  /* definition and creation of AlarmStateQueue */
  osMessageQDef(AlarmStateQueue, 2, 2);
  AlarmStateQueueHandle = osMessageCreate(osMessageQ(AlarmStateQueue), NULL);

  /* USER CODE BEGIN RTOS_QUEUES */
  /* add queues, ... */
  /* USER CODE END RTOS_QUEUES */

  /* Create the thread(s) */
  /* definition and creation of SensorTask */
  osThreadDef(SensorTask, StartSensorTask, osPriorityNormal, 0, 512);
  SensorTaskHandle = osThreadCreate(osThread(SensorTask), NULL);

  /* definition and creation of DisplayTask */
  osThreadDef(DisplayTask, StartDisplayTask, osPriorityNormal, 0, 512);
  DisplayTaskHandle = osThreadCreate(osThread(DisplayTask), NULL);

  /* definition and creation of EncoderTask */
  osThreadDef(EncoderTask, StartEncoderTask, osPriorityAboveNormal, 0, 512);
  EncoderTaskHandle = osThreadCreate(osThread(EncoderTask), NULL);

  /* USER CODE BEGIN RTOS_THREADS */

  /* USER CODE END RTOS_THREADS */

}

/* USER CODE BEGIN Header_StartSensorTask */
/**
  * @brief  Function implementing the SensorTask thread.
  * @param  argument: Not used
  * @retval None
  */
/* USER CODE END Header_StartSensorTask */
void StartSensorTask(void const * argument)
{
  /* USER CODE BEGIN StartSensorTask */
  osDelay(100);          // 错峰启动：最后启动（等DisplayTask 200ms、EncoderTask 先初始化）
  Flash_Load();          // 上电从 Flash 恢复阈值设置

  /* Infinite loop */
  for(;;)
  {
    SensorTask_Run();   // 采集传感器数据（温湿度、光照）
    osDelay(2000);      // 每2秒采集一次
  }
  /* USER CODE END StartSensorTask */
}

/* USER CODE BEGIN Header_StartDisplayTask */
/**
  * @brief  OLED 显示任务 — 正常监控显示 / 菜单参数显示
  * @param  argument: Not used
  * @retval None
  */
/* USER CODE END Header_StartDisplayTask */
void StartDisplayTask(void const * argument)
{
  /* USER CODE BEGIN StartDisplayTask */
  osDelay(200);

  for(;;)
  {
    DisplayTask_Run();
    osDelay(500);
  }
  /* USER CODE END StartDisplayTask */
}

/* USER CODE BEGIN Header_StartEncoderTask */
/**
  * @brief  编码器任务 — 旋转调节阈值 + 按键检测
  * @param  argument: Not used
  * @retval None
  */
/* USER CODE END Header_StartEncoderTask */
void StartEncoderTask(void const * argument)
{
  /* USER CODE BEGIN StartEncoderTask */
  Menu_Init();

  for(;;)
  {
    MenuTask_Run();
    osDelay(10);
  }
  /* USER CODE END StartEncoderTask */
}

/* Private application code --------------------------------------------------*/
/* USER CODE BEGIN Application */

/* USER CODE END Application */

