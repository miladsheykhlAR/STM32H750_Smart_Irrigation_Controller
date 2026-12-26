#include "Myapp.h"
#include "Paint.h"
#include "Menu.h"
#include <stdio.h>
#include <string.h>

extern UART_HandleTypeDef huart3;
extern I2C_HandleTypeDef hi2c4;

typedef enum
{
  APP_TOUCH_CALIBRATING = 0,
  APP_TOUCH_MENU,
  APP_TOUCH_PAINTING,
  APP_TOUCH_ERROR
} App_TouchMode;

static App_TouchMode app_touch_mode;
static Touch_CalibrationProgress calibration_progress;
static uint8_t calibration_prompt_valid;
static uint8_t calibration_prompt_target;
static uint8_t calibration_prompt_captured;
static uint8_t calibration_log_valid;
static uint8_t calibration_logged_target;
static const Touch_Point calibration_targets[TOUCH_CALIBRATION_POINT_COUNT] =
{
  {32U, 32U, 0U, 0U, 0U, 0U},
  {447U, 32U, 0U, 0U, 0U, 0U},
  {447U, 239U, 0U, 0U, 0U, 0U},
  {32U, 239U, 0U, 0U, 0U, 0U}
};

static void Myapp_DrawCalibrationPrompt(
    const Touch_CalibrationProgress *progress)
{
  const uint16_t calibration_bg = LCDTFT_RGB565(0U, 28U, 72U);
  const Touch_Point *target = &progress->target;
  char prompt[24];
  uint16_t left = (target->x > 12U) ? (uint16_t)(target->x - 12U) : 0U;
  uint16_t top = (target->y > 12U) ? (uint16_t)(target->y - 12U) : 0U;

  /* A bright, unmistakable calibration canvas also confirms LCD startup. */
  LcdTft_Clear(calibration_bg);
  (void)LcdTft_WriteString(12U, 12U, "TOUCH CALIBRATION",
                           LCDTFT_COLOR_WHITE, calibration_bg);
  (void)snprintf(prompt, sizeof(prompt), "TOUCH TARGET %u OF 4",
                 (unsigned)(progress->target_index + 1U));
  (void)LcdTft_WriteString(12U, 28U, prompt,
                           LCDTFT_COLOR_CYAN, calibration_bg);
  (void)LcdTft_WriteString(12U, 44U,
                           progress->target_captured ?
                           "RECORDED - RELEASE" : "HOLD TARGET, THEN RELEASE",
                           LCDTFT_COLOR_WHITE, calibration_bg);
  (void)LcdTft_DrawHLine(left, target->y, 25U, LCDTFT_COLOR_WHITE);
  (void)LcdTft_DrawVLine(target->x, top, 25U, LCDTFT_COLOR_WHITE);
  (void)LcdTft_FillRect((target->x > 2U) ? (uint16_t)(target->x - 2U) : 0U,
                        (target->y > 2U) ? (uint16_t)(target->y - 2U) : 0U,
                        5U, 5U, progress->target_captured ?
                        LCDTFT_COLOR_GREEN : LCDTFT_COLOR_YELLOW);
}

static void Myapp_UpdateTouch(void)
{
  if (app_touch_mode == APP_TOUCH_CALIBRATING)
  {
    uint8_t progress_changed;

    if (Touch_CalibrationPoll(&calibration_progress) != HAL_OK)
    {
      return;
    }

    if (calibration_progress.restarted != 0U)
    {
      calibration_log_valid = 0U;
    }

    if (calibration_progress.target_captured != 0U &&
        ((!calibration_log_valid) ||
         (calibration_logged_target != calibration_progress.target_index)))
    {
      char message[72];
      (void)snprintf(message, sizeof(message),
                     "CAL %u raw X=%u Y=%u -> target X=%u Y=%u\r\n",
                     (unsigned)(calibration_progress.target_index + 1U),
                     (unsigned)calibration_progress.raw.x,
                     (unsigned)calibration_progress.raw.y,
                     (unsigned)calibration_progress.target.x,
                     (unsigned)calibration_progress.target.y);
      (void)Myapp_UART_SendString(message, 100U);
      calibration_log_valid = 1U;
      calibration_logged_target = calibration_progress.target_index;
    }

    if (calibration_progress.complete != 0U)
    {
      Menu_Init();
      app_touch_mode = APP_TOUCH_MENU;
      return;
    }

    progress_changed = (uint8_t)(
        (calibration_prompt_valid == 0U) ||
        (calibration_prompt_target != calibration_progress.target_index) ||
        (calibration_prompt_captured != calibration_progress.target_captured) ||
        (calibration_progress.restarted != 0U));
    if (progress_changed != 0U)
    {
      Myapp_DrawCalibrationPrompt(&calibration_progress);
      calibration_prompt_valid = 1U;
      calibration_prompt_target = calibration_progress.target_index;
      calibration_prompt_captured = calibration_progress.target_captured;
    }
    return;
  }

  if (app_touch_mode == APP_TOUCH_MENU)
  {
    if (Menu_Update() == MENU_ACTION_OPEN_PAINT)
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
  calibration_prompt_valid = 0U;
  calibration_log_valid = 0U;
  touch_status = Touch_Init(&hi2c4);
  if ((touch_status == HAL_OK) &&
      (Touch_CalibrationBegin(calibration_targets) == HAL_OK))
  {
    memset(&calibration_progress, 0, sizeof(calibration_progress));
    calibration_progress.target = calibration_targets[0];
    Myapp_DrawCalibrationPrompt(&calibration_progress);
    calibration_prompt_valid = 1U;
    calibration_prompt_target = calibration_progress.target_index;
    calibration_prompt_captured = calibration_progress.target_captured;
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
