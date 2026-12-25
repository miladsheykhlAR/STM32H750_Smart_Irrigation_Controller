#ifndef LED_H
#define LED_H

#include "main.h"

typedef enum
{
  LED_ID_1 = 0, /* Red user LED: PJ2 */
  LED_ID_2      /* Green user LED: PI13 */
} Led_Id;

/* Call after HAL_Init. Configures both board user LEDs as GPIO outputs. */
void Led_Init(void);

HAL_StatusTypeDef Led_On(Led_Id led);
HAL_StatusTypeDef Led_Off(Led_Id led);
HAL_StatusTypeDef Led_Toggle(Led_Id led);
HAL_StatusTypeDef Led_Write(Led_Id led, GPIO_PinState state);
GPIO_PinState Led_Read(Led_Id led);

#endif /* LED_H */
