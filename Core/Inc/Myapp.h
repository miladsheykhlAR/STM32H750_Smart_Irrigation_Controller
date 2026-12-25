#ifndef MYAPP_H
#define MYAPP_H

#include "main.h"
#include "Led.h"
#include "LcdTft.h"
#include "Touch.h"

#define MYAPP_UART_BUFFER_SIZE 128U

void Myapp_Init(void);
void Myapp_Loop(void);

HAL_StatusTypeDef Myapp_UART_SendString(const char *text, uint32_t timeout);
HAL_StatusTypeDef Myapp_UART_ReadLine(char *buffer, uint16_t buffer_size,
                                      uint32_t timeout_per_character);

#endif /* MYAPP_H */
