#ifndef LCD_TFT_H
#define LCD_TFT_H

#include "main.h"
#include <stdint.h>

#define LCDTFT_WIDTH  480U
#define LCDTFT_HEIGHT 272U

/* RGB565 colors */
#define LCDTFT_COLOR_BLACK   0x0000U
#define LCDTFT_COLOR_WHITE   0xFFFFU
#define LCDTFT_COLOR_RED     0xF800U
#define LCDTFT_COLOR_GREEN   0x07E0U
#define LCDTFT_COLOR_BLUE    0x001FU
#define LCDTFT_COLOR_YELLOW  0xFFE0U
#define LCDTFT_COLOR_CYAN    0x07FFU
#define LCDTFT_COLOR_MAGENTA 0xF81FU
#define LCDTFT_COLOR_GRAY    0x8410U

#define LCDTFT_RGB565(red, green, blue) \
  (uint16_t)((((uint16_t)(red) & 0xF8U) << 8) | \
             (((uint16_t)(green) & 0xFCU) << 3) | \
             (((uint16_t)(blue) & 0xF8U) >> 3))

/* Requires MX_LTDC_Init and MX_GPIO_Init to have run. */
HAL_StatusTypeDef LcdTft_Init(void);
void LcdTft_DeInit(void);
void LcdTft_ShowDemo(void);
void LcdTft_ShowDebugPattern(void);
uint16_t LcdTft_GetWidth(void);
uint16_t LcdTft_GetHeight(void);

void LcdTft_BacklightOn(void);
void LcdTft_BacklightOff(void);
HAL_StatusTypeDef LcdTft_DisplayOn(void);
void LcdTft_DisplayOff(void);

void LcdTft_Clear(uint16_t color);
uint16_t *LcdTft_GetFramebuffer(void);
/* Pushes framebuffer changes from Cortex-M7 D-cache to LTDC-visible RAM. */
void LcdTft_Flush(void);
void LcdTft_BeginBatch(void);
void LcdTft_EndBatch(void);
HAL_StatusTypeDef LcdTft_DrawPixel(uint16_t x, uint16_t y, uint16_t color);
HAL_StatusTypeDef LcdTft_FillRect(uint16_t x, uint16_t y,
                                  uint16_t width, uint16_t height,
                                  uint16_t color);
HAL_StatusTypeDef LcdTft_DrawRect(uint16_t x, uint16_t y,
                                  uint16_t width, uint16_t height,
                                  uint16_t color);
HAL_StatusTypeDef LcdTft_DrawLine(uint16_t x0, uint16_t y0,
                                  uint16_t x1, uint16_t y1,
                                  uint16_t color);
HAL_StatusTypeDef LcdTft_DrawThickLine(uint16_t x0, uint16_t y0,
                                       uint16_t x1, uint16_t y1,
                                       uint16_t color, uint8_t width);
HAL_StatusTypeDef LcdTft_DrawEllipse(uint16_t x0, uint16_t y0,
                                     uint16_t x1, uint16_t y1,
                                     uint16_t color, uint8_t width);
HAL_StatusTypeDef LcdTft_DrawHLine(uint16_t x, uint16_t y,
                                   uint16_t width, uint16_t color);
HAL_StatusTypeDef LcdTft_DrawVLine(uint16_t x, uint16_t y,
                                   uint16_t height, uint16_t color);
HAL_StatusTypeDef LcdTft_DrawChar(uint16_t x, uint16_t y, char character,
                                  uint16_t foreground, uint16_t background);
HAL_StatusTypeDef LcdTft_DrawCharScaled(uint16_t x, uint16_t y, char character,
                                        uint8_t scale, uint16_t foreground,
                                        uint16_t background);
HAL_StatusTypeDef LcdTft_WriteString(uint16_t x, uint16_t y, const char *text,
                                     uint16_t foreground, uint16_t background);
HAL_StatusTypeDef LcdTft_WriteStringScaled(uint16_t x, uint16_t y,
                                           const char *text, uint8_t scale,
                                           uint16_t foreground,
                                           uint16_t background);

#endif /* LCD_TFT_H */
