#include "Myapp.h"
#include <stdio.h>
#include <string.h>

extern UART_HandleTypeDef huart3;
extern I2C_HandleTypeDef hi2c4;

void Myapp_Init(void)
{
  Led_Init();

  if (LcdTft_Init() != HAL_OK)
  {
    Error_Handler();
  }

  LcdTft_ShowDemo();
  (void)Touch_Init(&hi2c4);
}

void Myapp_Loop(void)
{
  static uint32_t last_led_tick;
  static uint32_t last_touch_tick;
  static uint8_t led_phase;
  Touch_Gesture gesture;
  uint32_t now = HAL_GetTick();

  if ((uint32_t)(now - last_touch_tick) >= 20U)
  {
    last_touch_tick = now;
    if ((Touch_Update(&gesture) == HAL_OK) &&
        (gesture.type != TOUCH_GESTURE_NONE))
    {
      char message[64];
      (void)snprintf(message, sizeof(message),
                     "Touch event %u: x=%u y=%u count=%u\r\n",
                     (unsigned)gesture.type, (unsigned)gesture.point.x,
                     (unsigned)gesture.point.y, (unsigned)gesture.touch_count);
      (void)Myapp_UART_SendString(message, 100U);
    }
  }

  if ((last_led_tick == 0U) || ((uint32_t)(now - last_led_tick) >= 1000U))
  {
    last_led_tick = now;
    led_phase ^= 1U;
    if (led_phase != 0U)
    {
      (void)Led_On(LED_ID_1);
      (void)Led_Off(LED_ID_2);
      (void)Myapp_UART_SendString("LED1 on, LED2 off\r\n", 100U);
    }
    else
    {
      (void)Led_Off(LED_ID_1);
      (void)Led_On(LED_ID_2);
      (void)Myapp_UART_SendString("LED1 off, LED2 on\r\n", 100U);
    }
  }
}

HAL_StatusTypeDef Myapp_UART_SendString(const char *text, uint32_t timeout)
{
  if (text == NULL)
  {
    return HAL_ERROR;
  }

  return HAL_UART_Transmit(&huart3, (uint8_t *)text,
                           (uint16_t)strlen(text), timeout);
}

HAL_StatusTypeDef Myapp_UART_ReadLine(char *buffer, uint16_t buffer_size,
                                      uint32_t timeout_per_character)
{
  uint16_t length = 0U;
  uint8_t character;
  HAL_StatusTypeDef status;

  if ((buffer == NULL) || (buffer_size == 0U))
  {
    return HAL_ERROR;
  }

  buffer[0] = '\0';

  while (length < (buffer_size - 1U))
  {
    status = HAL_UART_Receive(&huart3, &character, 1U, timeout_per_character);
    if (status != HAL_OK)
    {
      buffer[length] = '\0';
      return status;
    }

    if (character == '\n')
    {
      buffer[length] = '\0';
      return HAL_OK;
    }

    if (character != '\r')
    {
      buffer[length++] = (char)character;
    }
  }

  buffer[length] = '\0';
  return HAL_ERROR;
}
