#include "Myapp.h"
#include "Paint.h"
#include <stdio.h>
#include <string.h>

#define MYAPP_TOUCH_RAW_MAX 1023U

extern UART_HandleTypeDef huart3;
extern I2C_HandleTypeDef hi2c4;

typedef enum
{
  APP_TOUCH_CALIBRATING = 0,
  APP_TOUCH_PAINTING,
  APP_TOUCH_ERROR
} App_TouchMode;

static App_TouchMode app_touch_mode;
static uint8_t calibration_target_index;
static uint8_t calibration_touch_down;
static uint8_t calibration_target_captured;
static uint8_t calibration_sample_count;
static uint32_t calibration_x_sum;
static uint32_t calibration_y_sum;
static Touch_Point calibration_raw[4];
static const Touch_Point calibration_screen[4] =
{
  {32U, 32U, 0U, 0U, 0U, 0U},
  {447U, 32U, 0U, 0U, 0U, 0U},
  {447U, 239U, 0U, 0U, 0U, 0U},
  {32U, 239U, 0U, 0U, 0U, 0U}
};

static void Myapp_DrawCalibrationPrompt(void)
{
  const uint16_t calibration_bg = LCDTFT_RGB565(0U, 28U, 72U);
  const Touch_Point *target = &calibration_screen[calibration_target_index];
  char prompt[24];
  uint16_t left = (target->x > 12U) ? (uint16_t)(target->x - 12U) : 0U;
  uint16_t top = (target->y > 12U) ? (uint16_t)(target->y - 12U) : 0U;

  /* A bright, unmistakable calibration canvas also confirms LCD startup. */
  LcdTft_Clear(calibration_bg);
  (void)LcdTft_WriteString(12U, 12U, "TOUCH CALIBRATION",
                           LCDTFT_COLOR_WHITE, calibration_bg);
  (void)snprintf(prompt, sizeof(prompt), "TOUCH TARGET %u OF 4",
                 (unsigned)(calibration_target_index + 1U));
  (void)LcdTft_WriteString(12U, 28U, prompt,
                           LCDTFT_COLOR_CYAN, calibration_bg);
  (void)LcdTft_WriteString(12U, 44U,
                           calibration_target_captured ?
                           "RECORDED - RELEASE" : "HOLD TARGET, THEN RELEASE",
                           LCDTFT_COLOR_WHITE, calibration_bg);
  (void)LcdTft_DrawHLine(left, target->y, 25U, LCDTFT_COLOR_WHITE);
  (void)LcdTft_DrawVLine(target->x, top, 25U, LCDTFT_COLOR_WHITE);
  (void)LcdTft_FillRect((target->x > 2U) ? (uint16_t)(target->x - 2U) : 0U,
                        (target->y > 2U) ? (uint16_t)(target->y - 2U) : 0U,
                        5U, 5U, calibration_target_captured ?
                        LCDTFT_COLOR_GREEN : LCDTFT_COLOR_YELLOW);
}

static void Myapp_UpdateTouch(void)
{
  Touch_State touch;

  if (app_touch_mode == APP_TOUCH_CALIBRATING)
  {
    if (Touch_GetRawState(&touch) != HAL_OK)
    {
      return;
    }

    if (touch.count == 0U)
    {
      uint8_t finished_target = calibration_target_captured;
      calibration_touch_down = 0U;
      calibration_sample_count = 0U;
      calibration_x_sum = 0U;
      calibration_y_sum = 0U;
      calibration_target_captured = 0U;
      if (finished_target != 0U)
      {
        calibration_target_index++;
        if (calibration_target_index < 4U)
        {
          Myapp_DrawCalibrationPrompt();
        }
        else if (Touch_Calibrate4Point(calibration_raw,
                                       calibration_screen) == HAL_OK)
        {
          if (Paint_Init(&huart3) == HAL_OK)
          {
            app_touch_mode = APP_TOUCH_PAINTING;
          }
          else
          {
            app_touch_mode = APP_TOUCH_ERROR;
          }
        }
        else
        {
          calibration_target_index = 0U;
          Myapp_DrawCalibrationPrompt();
        }
      }
      return;
    }

    if (calibration_touch_down == 0U)
    {
      calibration_touch_down = 1U;
      calibration_sample_count = 0U;
      calibration_x_sum = 0U;
      calibration_y_sum = 0U;
    }

    /* Average four 20 ms samples, then visibly acknowledge the touch. */
    if (calibration_target_captured != 0U)
    {
      return;
    }
    /* FT5336 can briefly return 0xFFF for an unsettled/invalid coordinate.
     * Discard it and keep waiting for four consecutive valid samples. */
    if ((touch.points[0].x > MYAPP_TOUCH_RAW_MAX) ||
        (touch.points[0].y > MYAPP_TOUCH_RAW_MAX))
    {
      calibration_sample_count = 0U;
      calibration_x_sum = 0U;
      calibration_y_sum = 0U;
      return;
    }
    if (calibration_sample_count < 4U)
    {
      calibration_x_sum += touch.points[0].x;
      calibration_y_sum += touch.points[0].y;
      calibration_sample_count++;
    }
    if (calibration_sample_count < 4U)
    {
      return;
    }

    calibration_raw[calibration_target_index] = touch.points[0];
    calibration_raw[calibration_target_index].x =
        (uint16_t)(calibration_x_sum / 4U);
    calibration_raw[calibration_target_index].y =
        (uint16_t)(calibration_y_sum / 4U);
    calibration_target_captured = 1U;
    {
      char message[72];
      (void)snprintf(message, sizeof(message),
                     "CAL %u raw X=%u Y=%u -> target X=%u Y=%u\r\n",
                     (unsigned)(calibration_target_index + 1U),
                     (unsigned)calibration_raw[calibration_target_index].x,
                     (unsigned)calibration_raw[calibration_target_index].y,
                     (unsigned)calibration_screen[calibration_target_index].x,
                     (unsigned)calibration_screen[calibration_target_index].y);
      (void)Myapp_UART_SendString(message, 100U);
    }
    Myapp_DrawCalibrationPrompt();
    return;
  }

  if (app_touch_mode == APP_TOUCH_PAINTING)
  {
    Paint_Update();
  }
}

void Myapp_Init(void)
{
  HAL_StatusTypeDef touch_status;

  Led_Init();

  if (LcdTft_Init() != HAL_OK)
  {
    Error_Handler();
  }

  app_touch_mode = APP_TOUCH_CALIBRATING;
  calibration_target_index = 0U;
  calibration_touch_down = 0U;
  calibration_target_captured = 0U;
  calibration_sample_count = 0U;
  calibration_x_sum = 0U;
  calibration_y_sum = 0U;
  touch_status = Touch_Init(&hi2c4);
  if (touch_status == HAL_OK)
  {
    Myapp_DrawCalibrationPrompt();
  }
  else
  {
    app_touch_mode = APP_TOUCH_ERROR;
    LcdTft_Clear(LCDTFT_COLOR_BLACK);
    (void)LcdTft_WriteString(12U, 12U, "TOUCH INIT FAILED",
                             LCDTFT_COLOR_RED, LCDTFT_COLOR_BLACK);
  }
}

void Myapp_Loop(void)
{
  static uint32_t last_led_tick;
  static uint32_t last_touch_tick;
  static uint8_t led_phase;
  uint32_t now = HAL_GetTick();

  if ((uint32_t)(now - last_touch_tick) >= 20U)
  {
    last_touch_tick = now;
    Myapp_UpdateTouch();
  }

  if ((last_led_tick == 0U) || ((uint32_t)(now - last_led_tick) >= 1000U))
  {
    last_led_tick = now;
    led_phase ^= 1U;
    if (led_phase != 0U)
    {
      (void)Led_On(LED_ID_1);
      (void)Led_Off(LED_ID_2);
    }
    else
    {
      (void)Led_Off(LED_ID_1);
      (void)Led_On(LED_ID_2);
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
