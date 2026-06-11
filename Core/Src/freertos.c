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
  * If no LICENSE file comes with this software, it is provided AS-IS.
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
#include "bsp_hcsr04.h"
#include "bsp_oled.h"
#include "modbus.h"
#include <stdio.h>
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
/* 传感器数据全局变量 (任务间共享) */
volatile float g_distance = 0.0f;
volatile uint16_t g_temp_raw = 0;
volatile uint16_t g_humid_raw = 0;
volatile uint8_t g_modbus_ok = 0;
/* USER CODE END Variables */
osThreadId SensorTaskHandle;
osThreadId DisplayTaskHandle;

/* Private function prototypes -----------------------------------------------*/
/* USER CODE BEGIN FunctionPrototypes */

/* USER CODE END FunctionPrototypes */

void StartDefaultTask(void const * argument);
void StartDisplayTask(void const * argument);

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
  /* place for user code */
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

  /* USER CODE BEGIN RTOS_MUTEX */
  /* add mutexes, ... */
  /* USER CODE END RTOS_MUTEX */

  /* USER CODE BEGIN RTOS_SEMAPHORES */
  /* add semaphores, ... */
  /* USER CODE END RTOS_SEMAPHORES */

  /* USER CODE BEGIN RTOS_TIMERS */
  /* start timers, add new ones, ... */
  /* USER CODE END RTOS_TIMERS */

  /* USER CODE BEGIN RTOS_QUEUES */
  /* add queues, ... */
  /* USER CODE END RTOS_QUEUES */

  /* Create the thread(s) */
  /* definition and creation of SensorTask */
  osThreadDef(SensorTask, StartDefaultTask, osPriorityNormal, 0, 256);
  SensorTaskHandle = osThreadCreate(osThread(SensorTask), NULL);

  /* definition and creation of DisplayTask */
  osThreadDef(DisplayTask, StartDisplayTask, osPriorityNormal, 0, 256);
  DisplayTaskHandle = osThreadCreate(osThread(DisplayTask), NULL);

  /* USER CODE BEGIN RTOS_THREADS */
  /* add threads, ... */
  /* USER CODE END RTOS_THREADS */

}

/* USER CODE BEGIN Header_StartDefaultTask */
/**
  * @brief  Function implementing the SensorTask thread.
  *         传感器采集任务: HC-SR04 测距 + Modbus 温湿度
  *         每 2 秒采集一次
  * @param  argument: Not used
  * @retval None
  */
/* USER CODE END Header_StartDefaultTask */
void StartDefaultTask(void const * argument)
{
  /* USER CODE BEGIN StartDefaultTask */
  uint16_t temp_raw, humid_raw;

  /* 等待外设初始化完成 (main 中已初始化) */
  osDelay(100);

  /* Infinite loop */
  for(;;)
  {
//    /* ---- [注释保留] HC-SR04 测距 ---- */
//    g_distance = HCSR04_GetDistance();
//
//    if (g_distance > 0.0f && g_distance >= 2.0f && g_distance <= 400.0f)
//    {
//      printf("Distance: %.2f cm\r\n", g_distance);
//
//      if (g_distance >= 20.0f && g_distance <= 30.0f)
//      {
//        HAL_GPIO_WritePin(GPIOC, GPIO_PIN_13, GPIO_PIN_RESET);  /* 亮 LED */
//      }
//      else
//      {
//        HAL_GPIO_WritePin(GPIOC, GPIO_PIN_13, GPIO_PIN_SET);    /* 灭 LED */
//      }
//    }

    /* ---- Modbus 温湿度采集 ---- */
    g_modbus_ok = Modbus_Get_TempHumid(&temp_raw, &humid_raw);
    if (g_modbus_ok)
    {
      g_temp_raw = temp_raw;
      g_humid_raw = humid_raw;
      printf("T: %.1fC  H: %.1f%%\r\n", temp_raw / 10.0f, humid_raw / 10.0f);
    }
    else
    {
      printf("Modbus read FAIL\r\n");
    }

    osDelay(2000);  /* 每 2 秒采集一次 */
  }
  /* USER CODE END StartDefaultTask */
}

/* USER CODE BEGIN Header_StartDisplayTask */
/**
* @brief Function implementing the DisplayTask thread.
*        显示刷新任务: 读取 SensorTask 更新的全局变量并刷新 OLED
*        每 500ms 刷新一次
* @param argument: Not used
* @retval None
*/
/* USER CODE END Header_StartDisplayTask */
void StartDisplayTask(void const * argument)
{
  /* USER CODE BEGIN StartDisplayTask */
  float dist_display = -1.0f;
  uint16_t last_temp = 0xFFFF, last_humid = 0xFFFF;
  uint8_t last_modbus = 0;

  /* Infinite loop */
  for(;;)
  {
    /* ---- 更新 OLED 显示 ---- */
    OLED_Clear();

    /* 第 0 行: 标题 */
    OLED_ShowString(0, 0, "Gateway v1.0");

    /* 第 2 行: 距离 */
    OLED_ShowString(0, 2, "Dist:");
    if (g_distance > 0.0f && g_distance <= 400.0f)
    {
      OLED_ShowNum(36, 2, (uint32_t)(g_distance), 4);
      OLED_ShowString(66, 2, "cm");
    }
    else
    {
      OLED_ShowString(36, 2, "----");
    }

    /* 第 4 行: 温度 */
    if (g_modbus_ok)
    {
      OLED_ShowString(0, 4, "T: ");
      OLED_ShowNum(16, 4, g_temp_raw / 10, 3);
      OLED_ShowChar(40, 4, '.');
      OLED_ShowChar(46, 4, '0' + (g_temp_raw % 10));
      OLED_ShowString(52, 4, "C");

      /* 第 5 行: 湿度 */
      OLED_ShowString(0, 5, "H: ");
      OLED_ShowNum(16, 5, g_humid_raw / 10, 3);
      OLED_ShowChar(40, 5, '.');
      OLED_ShowChar(46, 5, '0' + (g_humid_raw % 10));
      OLED_ShowString(52, 5, "%");
    }
    else
    {
      OLED_ShowString(0, 4, "Modbus: FAIL");
    }

    OLED_Refresh();

    osDelay(500);  /* 每 500ms 刷新显示 */
  }
  /* USER CODE END StartDisplayTask */
}

/* Private application code --------------------------------------------------*/
/* USER CODE BEGIN Application */

/* USER CODE END Application */

