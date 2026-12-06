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
#include "tim.h"
#include "usart.h"
#include "protocol.h"
#include "pid.h"
#include <stdio.h>
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
#define RX_DMA_SIZE 64
/* Paketlerin geldigi UART:
 *   huart2 = ST-Link sanal seri port (PC ile test, USB-TTL gerekmez)
 *   huart1 = PA9/PA10 (ESP32-CAM baglaninca buna cevir)       */
#define LINK_UART huart2

/* --- Kontrol (Adim 5) --- */
#define CTRL_PERIOD_MS     20      /* 50 Hz kontrol dongusu */
#define IMG_CENTER         500     /* 0..1000 olcegin ortasi */
#define DEADBAND           15      /* merkeze bu kadar yakinsa kipirdama */
#define SERVO_MIN_US       1000
#define SERVO_MAX_US       2000
#define PAN_DIR            (+1)    /* servo ters donerse -1 yap */
#define TILT_DIR           (+1)
#define TARGET_TIMEOUT_MS  0       /* 0 = kapali (Docklight testi). Kamerayla 500 yap. */

/* --- Servo test modu (Adim 3b) ---
 *   0 = normal calisma (PID)
 *   1 = iki servo ortada (1500 us) -> braketi bu konumda tak
 *   2 = sadece PAN suzulur: 1500 -> 1000 -> 1500 -> 2000 (1,5 s arayla)
 *   3 = sadece TILT suzulur (ayni sira)
 *   4 = sirayla: 6 s PAN, 6 s TILT (montajli test)                                  */
#define SERVO_TEST_MODE    1
/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
/* USER CODE BEGIN Variables */
static uint8_t rx_dma[RX_DMA_SIZE];    /* DMA'nin surekli doldurdugu dairesel tampon */
static proto_parser_t parser;

/* commTask yazar, controlTask okur. Kopyalarken kritik bolge kullaniliyor. */
static target_msg_t g_target;
static uint32_t     g_target_tick;     /* paketin geldigi an (ms) */
static uint8_t      g_target_valid;    /* en az bir gecerli paket geldi mi */

static pid_ctrl_t pid_pan, pid_tilt;
/* USER CODE END Variables */
/* Definitions for defaultTask */
osThreadId_t defaultTaskHandle;
const osThreadAttr_t defaultTask_attributes = {
  .name = "defaultTask",
  .stack_size = 128 * 4,
  .priority = (osPriority_t) osPriorityNormal,
};
/* Definitions for commTask */
osThreadId_t commTaskHandle;
const osThreadAttr_t commTask_attributes = {
  .name = "commTask",
  .stack_size = 512 * 4,
  .priority = (osPriority_t) osPriorityAboveNormal,
};
/* Definitions for controlTask */
osThreadId_t controlTaskHandle;
const osThreadAttr_t controlTask_attributes = {
  .name = "controlTask",
  .stack_size = 512 * 4,
  .priority = (osPriority_t) osPriorityNormal,
};

/* Private function prototypes -----------------------------------------------*/
/* USER CODE BEGIN FunctionPrototypes */
static void servo_set_us(uint32_t ch, uint16_t us)
{
  if (us < 1000) us = 1000;
  if (us > 2000) us = 2000;
  __HAL_TIM_SET_COMPARE(&htim3, ch, us);
}
/* USER CODE END FunctionPrototypes */

void StartDefaultTask(void *argument);
void StartCommTask(void *argument);
void StartControlTask(void *argument);

void MX_FREERTOS_Init(void); /* (MISRA C 2004 rule 8.1) */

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
  /* creation of defaultTask */
  defaultTaskHandle = osThreadNew(StartDefaultTask, NULL, &defaultTask_attributes);

  /* creation of commTask */
  commTaskHandle = osThreadNew(StartCommTask, NULL, &commTask_attributes);

  /* creation of controlTask */
  controlTaskHandle = osThreadNew(StartControlTask, NULL, &controlTask_attributes);

  /* USER CODE BEGIN RTOS_THREADS */
  /* add threads, ... */
  /* USER CODE END RTOS_THREADS */

  /* USER CODE BEGIN RTOS_EVENTS */
  /* add events, ... */
  /* USER CODE END RTOS_EVENTS */

}

/* USER CODE BEGIN Header_StartDefaultTask */
/**
  * @brief  Function implementing the defaultTask thread.
  * @param  argument: Not used
  * @retval None
  */
/* USER CODE END Header_StartDefaultTask */
void StartDefaultTask(void *argument)
{
  /* USER CODE BEGIN StartDefaultTask */
  /* Servolari artik controlTask suruyor. Bu task sadece "kart calisiyor" isigi. */
  for(;;)
  {
    HAL_GPIO_TogglePin(LD2_GPIO_Port, LD2_Pin);
    osDelay(500);
  }
  /* USER CODE END StartDefaultTask */
}

/* USER CODE BEGIN Header_StartCommTask */
/**
* @brief Function implementing the commTask thread.
* @param argument: Not used
* @retval None
*/
/* USER CODE END Header_StartCommTask */
void StartCommTask(void *argument)
{
  /* USER CODE BEGIN StartCommTask */
  proto_init(&parser);
  HAL_UARTEx_ReceiveToIdle_DMA(&LINK_UART, rx_dma, RX_DMA_SIZE);

  uint16_t old_pos = 0;
  target_msg_t msg;

  /* Infinite loop */
  for(;;)
  {
    osThreadFlagsWait(0x01, osFlagsWaitAny, osWaitForever);

    /* DMA su an tamponun neresine yaziyor? */
    uint16_t pos = RX_DMA_SIZE - __HAL_DMA_GET_COUNTER(LINK_UART.hdmarx);
    if (pos == RX_DMA_SIZE) pos = 0;

    /* Son bakistan beri gelen her bayti ayristiriciya ver */
    while (old_pos != pos) {
      if (proto_feed(&parser, rx_dma[old_pos], &msg)) {
        /* Yazdirmak artik controlTask'in isi; burada sadece son hedefi sakla */
        taskENTER_CRITICAL();
        g_target = msg;
        g_target_tick = osKernelGetTickCount();
        g_target_valid = 1;
        taskEXIT_CRITICAL();
      }
      old_pos = (uint16_t)((old_pos + 1) % RX_DMA_SIZE);
    }
  }
  /* USER CODE END StartCommTask */
}

/* USER CODE BEGIN Header_StartControlTask */
/**
* @brief Function implementing the controlTask thread.
* @param argument: Not used
* @retval None
*/
/* USER CODE END Header_StartControlTask */
void StartControlTask(void *argument)
{
  /* USER CODE BEGIN StartControlTask */
  /* Kazanclar 20 ms'lik adim basina. Ilk degerler simulasyonda denendi;
   * gercek ayar servolar takilinca yapilacak.
   *                   kp     ki    kd     i_sinir  adim_sinir(us) */
  pid_init(&pid_pan,  0.02f, 0.0f, 0.005f, 5.0f,    20.0f);
  pid_init(&pid_tilt, 0.02f, 0.0f, 0.005f, 5.0f,    20.0f);

  float pan_us  = 1500.0f;
  float tilt_us = 1500.0f;
  uint8_t print_div = 0;
  char line[96];
  uint32_t next = osKernelGetTickCount();

  /* Infinite loop */
  for(;;)
  {
    next += CTRL_PERIOD_MS;
    osDelayUntil(next);                 /* tam 20 ms'de bir calis */

    /* 1) Son hedefi guvenli sekilde kopyala */
    target_msg_t t;
    uint32_t rx_tick;
    uint8_t valid;
    taskENTER_CRITICAL();
    t = g_target;
    rx_tick = g_target_tick;
    valid = g_target_valid;
    taskEXIT_CRITICAL();

    int have_target = valid && (t.conf > 0);
    if (TARGET_TIMEOUT_MS > 0 && (osKernelGetTickCount() - rx_tick) > TARGET_TIMEOUT_MS)
      have_target = 0;                  /* kamera sustu: hedef yok say */

    /* 2) Hata = hedefin merkezden uzakligi */
    int err_x = 0, err_y = 0;
    if (have_target) {
      err_x = (int)t.x - IMG_CENTER;
      err_y = (int)t.y - IMG_CENTER;
      if (err_x > -DEADBAND && err_x < DEADBAND) err_x = 0;
      if (err_y > -DEADBAND && err_y < DEADBAND) err_y = 0;

      /* 3) PID -> duzeltme, 4) yeni_aci = eski_aci + duzeltme */
      pan_us  += PAN_DIR  * pid_update(&pid_pan,  (float)err_x);
      tilt_us += TILT_DIR * pid_update(&pid_tilt, (float)err_y);
    } else {
      /* Hedef yok: servo yerinde kalsin, birikenler sifirlansin */
      pid_reset(&pid_pan);
      pid_reset(&pid_tilt);
    }

#if SERVO_TEST_MODE != 0
    {
      /* Test modunda PID ciktisini ez: servolari elle belirledigimiz konuma gotur */
      static const uint16_t sweep[] = {1500, 1000, 1500, 2000};
      float v = (float)sweep[(osKernelGetTickCount() / 1500U) % 4U];
      pan_us  = 1500.0f;
      tilt_us = 1500.0f;
      if (SERVO_TEST_MODE == 2) pan_us  = v;
      if (SERVO_TEST_MODE == 3) tilt_us = v;
      if (SERVO_TEST_MODE == 4) {          /* once 6 s pan, sonra 6 s tilt */
        if (((osKernelGetTickCount() / 6000U) % 2U) == 0U) pan_us = v; else tilt_us = v;
      }
    }
#endif

    /* 5) Sinirla ve servoya yaz */
    if (pan_us  < SERVO_MIN_US) pan_us  = SERVO_MIN_US;
    if (pan_us  > SERVO_MAX_US) pan_us  = SERVO_MAX_US;
    if (tilt_us < SERVO_MIN_US) tilt_us = SERVO_MIN_US;
    if (tilt_us > SERVO_MAX_US) tilt_us = SERVO_MAX_US;
    servo_set_us(TIM_CHANNEL_1, (uint16_t)(pan_us  + 0.5f));
    servo_set_us(TIM_CHANNEL_2, (uint16_t)(tilt_us + 0.5f));

    /* 6) 5 Hz telemetri (her 10 adimda bir) */
    if (++print_div >= 10) {
      print_div = 0;
      int n = snprintf(line, sizeof line,
                       "hedef=%s seq=%3u err_x=%4d err_y=%4d pan=%4u tilt=%4u | ok=%lu crc_hata=%lu\r\n",
                       have_target ? "VAR" : "YOK", t.seq, err_x, err_y,
                       (unsigned)(pan_us + 0.5f), (unsigned)(tilt_us + 0.5f),
                       parser.ok_count, parser.crc_errors);
      HAL_UART_Transmit(&huart2, (uint8_t *)line, (uint16_t)n, 20);
    }
  }
  /* USER CODE END StartControlTask */
}

/* Private application code --------------------------------------------------*/
/* USER CODE BEGIN Application */
/* DMA yarim/tam doldugunda veya hat bosaldiginda (IDLE) HAL bunu cagirir.
 * Kesme icinde is yapmiyoruz, sadece commTask'i uyandiriyoruz. */
void HAL_UARTEx_RxEventCallback(UART_HandleTypeDef *huart, uint16_t Size)
{
  (void)Size;
  if (huart->Instance == LINK_UART.Instance)
    osThreadFlagsSet(commTaskHandle, 0x01);
}

/* Gurultu/overrun hatasinda HAL alimi durdurur; yeniden baslatiyoruz. */
void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
  if (huart->Instance == LINK_UART.Instance)
    HAL_UARTEx_ReceiveToIdle_DMA(&LINK_UART, rx_dma, RX_DMA_SIZE);
}
/* USER CODE END Application */


