#ifndef PAINT_H
#define PAINT_H

#include "LcdTft.h"
#include "Touch.h"

typedef enum
{
  PAINT_TOOL_BRUSH = 0,
  PAINT_TOOL_LINE,
  PAINT_TOOL_RECTANGLE,
  PAINT_TOOL_ELLIPSE,
  PAINT_TOOL_ERASER,
  PAINT_TOOL_SELECT
} Paint_Tool;

/* Starts the painting canvas after Touch_Init and touch calibration. */
HAL_StatusTypeDef Paint_Init(UART_HandleTypeDef *log_uart);
/* Poll regularly (about every 10-20 ms) from the application's main loop. */
void Paint_Update(void);

void Paint_ClearCanvas(void);
void Paint_Undo(void);
void Paint_SetTool(Paint_Tool tool);
void Paint_SetColor(uint16_t rgb565);
void Paint_SetBrushSize(uint8_t pixels);
void Paint_RotateCanvas180(void);
uint8_t Paint_GetRotation180(void);

#endif /* PAINT_H */
