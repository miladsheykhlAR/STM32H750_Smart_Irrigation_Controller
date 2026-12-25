#include "Led.h"
#include <stddef.h>

static GPIO_TypeDef *Led_GetPort(Led_Id led)
{
  switch (led)
  {
    case LED_ID_1:
      return LD1_GPIO_Port;
    case LED_ID_2:
      return LD2_GPIO_Port;
    default:
      return NULL;
  }
}

static uint16_t Led_GetPin(Led_Id led)
{
  switch (led)
  {
    case LED_ID_1:
      return LD1_Pin;
    case LED_ID_2:
      return LD2_Pin;
    default:
      return 0U;
  }
}

void Led_Init(void)
{
  GPIO_InitTypeDef gpio = {0};

  __HAL_RCC_GPIOJ_CLK_ENABLE();
  __HAL_RCC_GPIOI_CLK_ENABLE();

  HAL_GPIO_WritePin(LD1_GPIO_Port, LD1_Pin, GPIO_PIN_RESET);
  HAL_GPIO_WritePin(LD2_GPIO_Port, LD2_Pin, GPIO_PIN_RESET);

  gpio.Mode = GPIO_MODE_OUTPUT_PP;
  gpio.Pull = GPIO_NOPULL;
  gpio.Speed = GPIO_SPEED_FREQ_VERY_HIGH;

  gpio.Pin = LD1_Pin;
  HAL_GPIO_Init(LD1_GPIO_Port, &gpio);

  gpio.Pin = LD2_Pin;
  HAL_GPIO_Init(LD2_GPIO_Port, &gpio);
}

HAL_StatusTypeDef Led_Write(Led_Id led, GPIO_PinState state)
{
  GPIO_TypeDef *port = Led_GetPort(led);
  uint16_t pin = Led_GetPin(led);

  if ((port == NULL) || ((state != GPIO_PIN_RESET) && (state != GPIO_PIN_SET)))
  {
    return HAL_ERROR;
  }

  HAL_GPIO_WritePin(port, pin, state);
  return HAL_OK;
}

HAL_StatusTypeDef Led_On(Led_Id led)
{
  return Led_Write(led, GPIO_PIN_SET);
}

HAL_StatusTypeDef Led_Off(Led_Id led)
{
  return Led_Write(led, GPIO_PIN_RESET);
}

HAL_StatusTypeDef Led_Toggle(Led_Id led)
{
  GPIO_TypeDef *port = Led_GetPort(led);
  uint16_t pin = Led_GetPin(led);

  if ((port == NULL) || (pin == 0U))
  {
    return HAL_ERROR;
  }

  HAL_GPIO_TogglePin(port, pin);
  return HAL_OK;
}

GPIO_PinState Led_Read(Led_Id led)
{
  GPIO_TypeDef *port = Led_GetPort(led);
  uint16_t pin = Led_GetPin(led);

  if ((port == NULL) || (pin == 0U))
  {
    return GPIO_PIN_RESET;
  }

  return HAL_GPIO_ReadPin(port, pin);
}
