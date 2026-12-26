#include "LcdTft.h"
#include <math.h>
#include <stddef.h>
#include <string.h>

extern LTDC_HandleTypeDef hltdc;

/* Kept in external SDRAM so internal SRAM remains available to the system. */
static uint16_t lcd_framebuffer[LCDTFT_WIDTH * LCDTFT_HEIGHT]
    __attribute__((section(".sdram"), aligned(32)));
static uint8_t lcd_initialized;
static uint8_t lcd_batch_depth;
static uint8_t lcd_batch_dirty;

static void LcdTft_FlushNow(void)
{
  /* SystemInit leaves D-cache disabled in this project. The framebuffer is
   * therefore already visible to LTDC; only clean it if cache is enabled. */
  if ((SCB->CCR & SCB_CCR_DC_Msk) != 0U)
  {
    SCB_CleanDCache_by_Addr((uint32_t *)lcd_framebuffer,
                            (int32_t)sizeof(lcd_framebuffer));
  }
  __DSB();
  lcd_batch_dirty = 0U;
}

/* The framebuffer is 32-byte aligned and its size is a multiple of 32. */
void LcdTft_Flush(void)
{
  if (lcd_batch_depth != 0U)
  {
    lcd_batch_dirty = 1U;
  }
  else
  {
    LcdTft_FlushNow();
  }
}

void LcdTft_BeginBatch(void)
{
  if (lcd_batch_depth < UINT8_MAX)
  {
    lcd_batch_depth++;
  }
}

void LcdTft_EndBatch(void)
{
  if (lcd_batch_depth != 0U)
  {
    lcd_batch_depth--;
    if ((lcd_batch_depth == 0U) && (lcd_batch_dirty != 0U))
    {
      LcdTft_FlushNow();
    }
  }
}

/* 5x7 font: uppercase letters, digits, space and common punctuation. */
static const char lcd_glyph_chars[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 .,:!?-_/%";
static const uint8_t lcd_glyphs[][5] =
{
  {0x7E,0x11,0x11,0x11,0x7E}, {0x7F,0x49,0x49,0x49,0x36},
  {0x3E,0x41,0x41,0x41,0x22}, {0x7F,0x41,0x41,0x22,0x1C},
  {0x7F,0x49,0x49,0x49,0x41}, {0x7F,0x09,0x09,0x09,0x01},
  {0x3E,0x41,0x49,0x49,0x7A}, {0x7F,0x08,0x08,0x08,0x7F},
  {0x00,0x41,0x7F,0x41,0x00}, {0x20,0x40,0x41,0x3F,0x01},
  {0x7F,0x08,0x14,0x22,0x41}, {0x7F,0x40,0x40,0x40,0x40},
  {0x7F,0x02,0x0C,0x02,0x7F}, {0x7F,0x04,0x08,0x10,0x7F},
  {0x3E,0x41,0x41,0x41,0x3E}, {0x7F,0x09,0x09,0x09,0x06},
  {0x3E,0x41,0x51,0x21,0x5E}, {0x7F,0x09,0x19,0x29,0x46},
  {0x46,0x49,0x49,0x49,0x31}, {0x01,0x01,0x7F,0x01,0x01},
  {0x3F,0x40,0x40,0x40,0x3F}, {0x1F,0x20,0x40,0x20,0x1F},
  {0x3F,0x40,0x38,0x40,0x3F}, {0x63,0x14,0x08,0x14,0x63},
  {0x07,0x08,0x70,0x08,0x07}, {0x61,0x51,0x49,0x45,0x43},
  {0x3E,0x45,0x49,0x51,0x3E}, {0x00,0x42,0x7F,0x40,0x00},
  {0x62,0x51,0x49,0x49,0x46}, {0x22,0x41,0x49,0x49,0x36},
  {0x18,0x14,0x12,0x7F,0x10}, {0x2F,0x49,0x49,0x49,0x31},
  {0x3E,0x49,0x49,0x49,0x32}, {0x01,0x71,0x09,0x05,0x03},
  {0x36,0x49,0x49,0x49,0x36}, {0x26,0x49,0x49,0x49,0x3E},
  {0x00,0x00,0x00,0x00,0x00}, {0x00,0x60,0x60,0x00,0x00},
  {0x00,0x40,0x20,0x00,0x00}, {0x00,0x36,0x36,0x00,0x00},
  {0x00,0x00,0x5F,0x00,0x00}, {0x02,0x01,0x51,0x09,0x06},
  {0x08,0x08,0x08,0x08,0x08}, {0x08,0x08,0x08,0x08,0x08},
  {0x20,0x10,0x08,0x04,0x02}, {0x63,0x13,0x08,0x64,0x63}
};

static const uint8_t *LcdTft_GetGlyph(char character)
{
  const char *glyph;

  if ((character >= 'a') && (character <= 'z'))
  {
    character = (char)(character - ('a' - 'A'));
  }

  glyph = strchr(lcd_glyph_chars, character);
  if (glyph == NULL)
  {
    glyph = strchr(lcd_glyph_chars, '?');
  }

  return lcd_glyphs[(uint32_t)(glyph - lcd_glyph_chars)];
}

HAL_StatusTypeDef LcdTft_Init(void)
{
  LTDC_LayerCfgTypeDef layer = {0};

  if (lcd_initialized != 0U)
  {
    return HAL_OK;
  }

  /* The panel reset is active low. */
  HAL_GPIO_WritePin(LCD_RST_GPIO_Port, LCD_RST_Pin, GPIO_PIN_RESET);
  HAL_Delay(20U);
  HAL_GPIO_WritePin(LCD_RST_GPIO_Port, LCD_RST_Pin, GPIO_PIN_SET);
  HAL_Delay(120U);

  layer.WindowX0 = 0U;
  layer.WindowX1 = LCDTFT_WIDTH;
  layer.WindowY0 = 0U;
  layer.WindowY1 = LCDTFT_HEIGHT;
  layer.PixelFormat = LTDC_PIXEL_FORMAT_RGB565;
  layer.Alpha = 255U;
  layer.Alpha0 = 0U;
  layer.BlendingFactor1 = LTDC_BLENDING_FACTOR1_CA;
  layer.BlendingFactor2 = LTDC_BLENDING_FACTOR2_CA;
  layer.FBStartAdress = (uint32_t)lcd_framebuffer;
  layer.ImageWidth = LCDTFT_WIDTH;
  layer.ImageHeight = LCDTFT_HEIGHT;

  if (HAL_LTDC_ConfigLayer(&hltdc, &layer, 0U) != HAL_OK)
  {
    return HAL_ERROR;
  }

  lcd_initialized = 1U;
  LcdTft_Clear(LCDTFT_COLOR_BLACK);
  return LcdTft_DisplayOn();
}

void LcdTft_DeInit(void)
{
  LcdTft_DisplayOff();
  lcd_initialized = 0U;
}

void LcdTft_ShowDemo(void)
{
  const uint16_t background = LCDTFT_RGB565(8U, 18U, 34U);
  const uint16_t panel = LCDTFT_RGB565(18U, 35U, 53U);
  const uint16_t panel_edge = LCDTFT_RGB565(38U, 62U, 80U);
  const uint16_t accent = LCDTFT_RGB565(20U, 190U, 170U);
  const uint16_t muted = LCDTFT_RGB565(150U, 170U, 185U);
  const uint16_t track = LCDTFT_RGB565(42U, 59U, 75U);

  LcdTft_Clear(background);
  (void)LcdTft_FillRect(0U, 0U, LCDTFT_WIDTH, 54U,
                        LCDTFT_RGB565(13U, 29U, 46U));
  (void)LcdTft_FillRect(0U, 52U, LCDTFT_WIDTH, 2U, accent);
  (void)LcdTft_WriteStringScaled(16U, 14U, "SMART IRRIGATION", 2U,
                                 LCDTFT_COLOR_WHITE,
                                 LCDTFT_RGB565(13U, 29U, 46U));
  (void)LcdTft_FillRect(359U, 14U, 105U, 27U,
                        LCDTFT_RGB565(20U, 67U, 66U));
  (void)LcdTft_WriteString(368U, 24U, "SYSTEM ONLINE",
                           LCDTFT_RGB565(125U, 245U, 210U),
                           LCDTFT_RGB565(20U, 67U, 66U));

  (void)LcdTft_FillRect(16U, 68U, 216U, 112U, panel);
  (void)LcdTft_DrawRect(16U, 68U, 216U, 112U, panel_edge);
  (void)LcdTft_WriteString(29U, 81U, "SOIL MOISTURE", muted, panel);
  (void)LcdTft_WriteStringScaled(29U, 101U, "68%", 3U,
                                 LCDTFT_COLOR_WHITE, panel);
  (void)LcdTft_WriteString(29U, 145U, "OPTIMAL", accent, panel);
  (void)LcdTft_FillRect(124U, 149U, 91U, 7U, track);
  (void)LcdTft_FillRect(124U, 149U, 62U, 7U, accent);

  (void)LcdTft_FillRect(248U, 68U, 216U, 112U, panel);
  (void)LcdTft_DrawRect(248U, 68U, 216U, 112U, panel_edge);
  (void)LcdTft_WriteString(261U, 81U, "WATER LEVEL", muted, panel);
  (void)LcdTft_WriteStringScaled(261U, 101U, "82%", 3U,
                                 LCDTFT_COLOR_WHITE, panel);
  (void)LcdTft_WriteString(261U, 145U, "TANK GOOD", accent, panel);
  (void)LcdTft_FillRect(356U, 149U, 91U, 7U, track);
  (void)LcdTft_FillRect(356U, 149U, 75U, 7U,
                        LCDTFT_RGB565(45U, 190U, 220U));

  (void)LcdTft_FillRect(16U, 194U, 448U, 62U, panel);
  (void)LcdTft_DrawRect(16U, 194U, 448U, 62U, panel_edge);
  (void)LcdTft_WriteString(29U, 207U, "PUMP STATUS", muted, panel);
  (void)LcdTft_FillRect(29U, 226U, 50U, 20U,
                        LCDTFT_RGB565(20U, 67U, 66U));
  (void)LcdTft_WriteString(42U, 232U, "ON",
                           LCDTFT_RGB565(125U, 245U, 210U),
                           LCDTFT_RGB565(20U, 67U, 66U));
  (void)LcdTft_FillRect(112U, 210U, 1U, 31U, panel_edge);
  (void)LcdTft_WriteString(132U, 207U, "CONTROL MODE", muted, panel);
  (void)LcdTft_WriteStringScaled(132U, 226U, "AUTO", 2U,
                                 LCDTFT_COLOR_WHITE, panel);
  (void)LcdTft_FillRect(345U, 214U, 1U, 24U, panel_edge);
  (void)LcdTft_WriteString(363U, 207U, "SENSORS", muted, panel);
  (void)LcdTft_WriteString(363U, 229U, "READY", accent, panel);
  LcdTft_Flush();
}

/* Known RGB565 bars for checking the LCD/framebuffer path without QSPI. */
void LcdTft_ShowDebugPattern(void)
{
  static const uint16_t bars[8] =
  {
    0xFFFFU, 0xFFE0U, 0x07FFU, 0x07E0U,
    0xF81FU, 0xF800U, 0x001FU, 0x0000U
  };
  static const uint16_t gray[8] =
  {
    0x0000U, 0x2104U, 0x4208U, 0x630CU,
    0x8410U, 0xA514U, 0xC618U, 0xFFFFU
  };
  uint8_t i;

  LcdTft_BeginBatch();
  LcdTft_Clear(LCDTFT_COLOR_BLACK);
  (void)LcdTft_FillRect(0U, 0U, LCDTFT_WIDTH, 34U,
                        LCDTFT_RGB565(12U, 24U, 40U));
  (void)LcdTft_WriteStringScaled(12U, 12U, "LCD RGB565 DEBUG", 2U,
                                 LCDTFT_COLOR_WHITE,
                                 LCDTFT_RGB565(12U, 24U, 40U));

  for (i = 0U; i < 8U; i++)
  {
    uint16_t x = (uint16_t)i * 60U;
    (void)LcdTft_FillRect(x, 38U, 60U, 178U, bars[i]);
    (void)LcdTft_FillRect(x, 220U, 60U, 36U, gray[i]);
  }

  (void)LcdTft_WriteString(12U, 264U, "WHITE YELLOW CYAN GREEN MAGENTA RED BLUE BLACK",
                           LCDTFT_COLOR_WHITE, LCDTFT_COLOR_BLACK);
  LcdTft_EndBatch();
}

uint16_t LcdTft_GetWidth(void)
{
  return LCDTFT_WIDTH;
}

uint16_t LcdTft_GetHeight(void)
{
  return LCDTFT_HEIGHT;
}

void LcdTft_BacklightOn(void)
{
  /* The .ioc configures PK0 as the LCD backlight GPIO output. */
  HAL_GPIO_WritePin(LCD_BL_GPIO_Port, LCD_BL_Pin, GPIO_PIN_SET);
  HAL_GPIO_WritePin(LCD_DISP_EN_GPIO_Port, LCD_DISP_EN_Pin, GPIO_PIN_SET);
}

void LcdTft_BacklightOff(void)
{
  HAL_GPIO_WritePin(LCD_BL_GPIO_Port, LCD_BL_Pin, GPIO_PIN_RESET);
  HAL_GPIO_WritePin(LCD_DISP_EN_GPIO_Port, LCD_DISP_EN_Pin, GPIO_PIN_RESET);
}

HAL_StatusTypeDef LcdTft_DisplayOn(void)
{
  if (lcd_initialized == 0U)
  {
    return HAL_ERROR;
  }

  /* ConfigLayer programs layer 0 but does not make the layer visible. */
  __HAL_LTDC_ENABLE(&hltdc);
  __HAL_LTDC_LAYER_ENABLE(&hltdc, 0U);
  __HAL_LTDC_RELOAD_IMMEDIATE_CONFIG(&hltdc);
  LcdTft_BacklightOn();
  return HAL_OK;
}

void LcdTft_DisplayOff(void)
{
  LcdTft_BacklightOff();
  __HAL_LTDC_DISABLE(&hltdc);
}

void LcdTft_Clear(uint16_t color)
{
  uint32_t pixel;

  for (pixel = 0U; pixel < (LCDTFT_WIDTH * LCDTFT_HEIGHT); pixel++)
  {
    lcd_framebuffer[pixel] = color;
  }
  LcdTft_Flush();
}

uint16_t *LcdTft_GetFramebuffer(void)
{
  return lcd_framebuffer;
}

HAL_StatusTypeDef LcdTft_DrawPixel(uint16_t x, uint16_t y, uint16_t color)
{
  if ((x >= LCDTFT_WIDTH) || (y >= LCDTFT_HEIGHT))
  {
    return HAL_ERROR;
  }

  lcd_framebuffer[(uint32_t)y * LCDTFT_WIDTH + x] = color;
  LcdTft_Flush();
  return HAL_OK;
}

HAL_StatusTypeDef LcdTft_FillRect(uint16_t x, uint16_t y,
                                  uint16_t width, uint16_t height,
                                  uint16_t color)
{
  uint32_t x_end;
  uint32_t y_end;
  uint32_t row;
  uint32_t column;

  if ((x >= LCDTFT_WIDTH) || (y >= LCDTFT_HEIGHT))
  {
    return HAL_ERROR;
  }

  if ((width == 0U) || (height == 0U))
  {
    return HAL_OK;
  }

  x_end = (uint32_t)x + width;
  y_end = (uint32_t)y + height;
  if (x_end > LCDTFT_WIDTH)
  {
    x_end = LCDTFT_WIDTH;
  }
  if (y_end > LCDTFT_HEIGHT)
  {
    y_end = LCDTFT_HEIGHT;
  }

  /* Use CPU stores here until the board's DMA2D path is validated. The
   * photographed DMA2D output had a changing line stride, corrupting fills. */
  for (row = y; row < y_end; row++)
  {
    for (column = x; column < x_end; column++)
    {
      lcd_framebuffer[row * LCDTFT_WIDTH + column] = color;
    }
  }

  LcdTft_Flush();
  return HAL_OK;
}

HAL_StatusTypeDef LcdTft_DrawHLine(uint16_t x, uint16_t y,
                                   uint16_t width, uint16_t color)
{
  return LcdTft_FillRect(x, y, width, 1U, color);
}

HAL_StatusTypeDef LcdTft_DrawVLine(uint16_t x, uint16_t y,
                                   uint16_t height, uint16_t color)
{
  return LcdTft_FillRect(x, y, 1U, height, color);
}

HAL_StatusTypeDef LcdTft_DrawRect(uint16_t x, uint16_t y,
                                  uint16_t width, uint16_t height,
                                  uint16_t color)
{
  if (((uint32_t)x + width > LCDTFT_WIDTH) ||
      ((uint32_t)y + height > LCDTFT_HEIGHT))
  {
    return HAL_ERROR;
  }
  if ((width == 0U) || (height == 0U))
  {
    return HAL_OK;
  }

  (void)LcdTft_DrawHLine(x, y, width, color);
  if (height > 1U)
  {
    (void)LcdTft_DrawHLine(x, (uint16_t)(y + height - 1U), width, color);
  }
  if (height > 2U)
  {
    (void)LcdTft_DrawVLine(x, (uint16_t)(y + 1U), (uint16_t)(height - 2U), color);
    if (width > 1U)
    {
      (void)LcdTft_DrawVLine((uint16_t)(x + width - 1U),
                             (uint16_t)(y + 1U), (uint16_t)(height - 2U), color);
    }
  }
  else if (width > 1U)
  {
    (void)LcdTft_DrawVLine(x, y, height, color);
    (void)LcdTft_DrawVLine((uint16_t)(x + width - 1U), y, height, color);
  }

  return HAL_OK;
}

HAL_StatusTypeDef LcdTft_DrawLine(uint16_t x0, uint16_t y0,
                                  uint16_t x1, uint16_t y1,
                                  uint16_t color)
{
  int32_t x = x0;
  int32_t y = y0;
  int32_t target_x = x1;
  int32_t target_y = y1;
  int32_t dx;
  int32_t dy;
  int32_t step_x;
  int32_t step_y;
  int32_t error;

  if ((x0 >= LCDTFT_WIDTH) || (x1 >= LCDTFT_WIDTH) ||
      (y0 >= LCDTFT_HEIGHT) || (y1 >= LCDTFT_HEIGHT))
  {
    return HAL_ERROR;
  }

  dx = (target_x >= x) ? (target_x - x) : (x - target_x);
  dy = (target_y >= y) ? (target_y - y) : (y - target_y);
  step_x = (x < target_x) ? 1 : -1;
  step_y = (y < target_y) ? 1 : -1;
  error = dx - dy;

  for (;;)
  {
    lcd_framebuffer[(uint32_t)y * LCDTFT_WIDTH + (uint32_t)x] = color;
    if ((x == target_x) && (y == target_y))
    {
      break;
    }

    {
      int32_t twice_error = 2 * error;
      if (twice_error > -dy)
      {
        error -= dy;
        x += step_x;
      }
      if (twice_error < dx)
      {
        error += dx;
        y += step_y;
      }
    }
  }

  LcdTft_Flush();
  return HAL_OK;
}

HAL_StatusTypeDef LcdTft_DrawThickLine(uint16_t x0, uint16_t y0,
                                       uint16_t x1, uint16_t y1,
                                       uint16_t color, uint8_t width)
{
  int32_t x = x0;
  int32_t y = y0;
  int32_t target_x = x1;
  int32_t target_y = y1;
  int32_t dx;
  int32_t dy;
  int32_t step_x;
  int32_t step_y;
  int32_t error;
  int32_t radius;

  if ((x0 >= LCDTFT_WIDTH) || (x1 >= LCDTFT_WIDTH) ||
      (y0 >= LCDTFT_HEIGHT) || (y1 >= LCDTFT_HEIGHT))
  {
    return HAL_ERROR;
  }
  if (width == 0U)
  {
    width = 1U;
  }
  radius = (int32_t)(width - 1U) / 2;
  dx = (target_x >= x) ? (target_x - x) : (x - target_x);
  dy = (target_y >= y) ? (target_y - y) : (y - target_y);
  step_x = (x < target_x) ? 1 : -1;
  step_y = (y < target_y) ? 1 : -1;
  error = dx - dy;

  for (;;)
  {
    int32_t py;
    for (py = y - radius; py <= y + radius; py++)
    {
      int32_t px;
      if ((py < 0) || (py >= (int32_t)LCDTFT_HEIGHT))
      {
        continue;
      }
      for (px = x - radius; px <= x + radius; px++)
      {
        if ((px >= 0) && (px < (int32_t)LCDTFT_WIDTH))
        {
          lcd_framebuffer[(uint32_t)py * LCDTFT_WIDTH + (uint32_t)px] = color;
        }
      }
    }
    if ((x == target_x) && (y == target_y))
    {
      break;
    }
    {
      int32_t twice_error = 2 * error;
      if (twice_error > -dy)
      {
        error -= dy;
        x += step_x;
      }
      if (twice_error < dx)
      {
        error += dx;
        y += step_y;
      }
    }
  }
  LcdTft_Flush();
  return HAL_OK;
}

HAL_StatusTypeDef LcdTft_DrawEllipse(uint16_t x0, uint16_t y0,
                                     uint16_t x1, uint16_t y1,
                                     uint16_t color, uint8_t width)
{
  uint16_t left;
  uint16_t right;
  uint16_t top;
  uint16_t bottom;
  float center_x;
  float center_y;
  float radius_x;
  float radius_y;
  uint32_t steps;
  uint32_t step;
  int32_t radius;

  if ((x0 >= LCDTFT_WIDTH) || (x1 >= LCDTFT_WIDTH) ||
      (y0 >= LCDTFT_HEIGHT) || (y1 >= LCDTFT_HEIGHT))
  {
    return HAL_ERROR;
  }
  left = (x0 < x1) ? x0 : x1;
  right = (x0 > x1) ? x0 : x1;
  top = (y0 < y1) ? y0 : y1;
  bottom = (y0 > y1) ? y0 : y1;
  if ((right == left) || (bottom == top))
  {
    return LcdTft_DrawThickLine(left, top, right, bottom, color, width);
  }
  if (width == 0U)
  {
    width = 1U;
  }
  radius = (int32_t)(width - 1U) / 2;
  center_x = ((float)left + (float)right) * 0.5f;
  center_y = ((float)top + (float)bottom) * 0.5f;
  radius_x = ((float)right - (float)left) * 0.5f;
  radius_y = ((float)bottom - (float)top) * 0.5f;
  steps = (uint32_t)((radius_x > radius_y) ? radius_x : radius_y) * 6U;
  if (steps < 48U)
  {
    steps = 48U;
  }
  for (step = 0U; step <= steps; step++)
  {
    float angle = (6.28318530718f * (float)step) / (float)steps;
    int32_t px = (int32_t)(center_x + radius_x * cosf(angle) + 0.5f);
    int32_t py = (int32_t)(center_y + radius_y * sinf(angle) + 0.5f);
    int32_t dy;
    for (dy = py - radius; dy <= py + radius; dy++)
    {
      int32_t dx;
      if ((dy < 0) || (dy >= (int32_t)LCDTFT_HEIGHT))
      {
        continue;
      }
      for (dx = px - radius; dx <= px + radius; dx++)
      {
        if ((dx >= 0) && (dx < (int32_t)LCDTFT_WIDTH))
        {
          lcd_framebuffer[(uint32_t)dy * LCDTFT_WIDTH + (uint32_t)dx] = color;
        }
      }
    }
  }
  LcdTft_Flush();
  return HAL_OK;
}

HAL_StatusTypeDef LcdTft_DrawCharScaled(uint16_t x, uint16_t y, char character,
                                        uint8_t scale, uint16_t foreground,
                                        uint16_t background)
{
  const uint8_t *glyph;
  uint32_t row;
  uint32_t column;
  uint32_t pixel_x;
  uint32_t pixel_y;

  if ((scale == 0U) ||
      ((uint32_t)x + 6U * scale > LCDTFT_WIDTH) ||
      ((uint32_t)y + 8U * scale > LCDTFT_HEIGHT))
  {
    return HAL_ERROR;
  }

  glyph = LcdTft_GetGlyph(character);
  for (row = 0U; row < 8U; row++)
  {
    for (column = 0U; column < 6U; column++)
    {
      uint16_t color = background;

      if ((row < 7U) && (column < 5U) &&
          ((glyph[column] & (1U << row)) != 0U))
      {
        color = foreground;
      }

      for (pixel_y = 0U; pixel_y < scale; pixel_y++)
      {
        for (pixel_x = 0U; pixel_x < scale; pixel_x++)
        {
          uint32_t draw_x = (uint32_t)x + column * scale + pixel_x;
          uint32_t draw_y = (uint32_t)y + row * scale + pixel_y;
          lcd_framebuffer[draw_y * LCDTFT_WIDTH + draw_x] = color;
        }
      }
    }
  }

  return HAL_OK;
}

HAL_StatusTypeDef LcdTft_DrawChar(uint16_t x, uint16_t y, char character,
                                  uint16_t foreground, uint16_t background)
{
  HAL_StatusTypeDef status = LcdTft_DrawCharScaled(x, y, character, 1U,
                                                   foreground, background);
  if (status == HAL_OK)
  {
    LcdTft_Flush();
  }
  return status;
}

HAL_StatusTypeDef LcdTft_WriteStringScaled(uint16_t x, uint16_t y,
                                           const char *text, uint8_t scale,
                                           uint16_t foreground,
                                           uint16_t background)
{
  uint32_t draw_x = x;
  uint32_t draw_y = y;
  uint32_t line_start_x = x;
  uint32_t char_width;
  uint32_t char_height;

  if ((text == NULL) || (scale == 0U) ||
      (x >= LCDTFT_WIDTH) || (y >= LCDTFT_HEIGHT))
  {
    return HAL_ERROR;
  }

  char_width = 6U * scale;
  char_height = 8U * scale;
  while (*text != '\0')
  {
    if (*text == '\n')
    {
      draw_x = line_start_x;
      draw_y += char_height;
      text++;
      continue;
    }

    if (draw_x + char_width > LCDTFT_WIDTH)
    {
      draw_x = line_start_x;
      draw_y += char_height;
    }

    if ((draw_x + char_width > LCDTFT_WIDTH) ||
        (draw_y + char_height > LCDTFT_HEIGHT))
    {
      return HAL_ERROR;
    }

    if (LcdTft_DrawCharScaled((uint16_t)draw_x, (uint16_t)draw_y,
                              *text, scale, foreground, background) != HAL_OK)
    {
      return HAL_ERROR;
    }

    draw_x += char_width;
    text++;
  }

  LcdTft_Flush();
  return HAL_OK;
}

HAL_StatusTypeDef LcdTft_WriteString(uint16_t x, uint16_t y, const char *text,
                                     uint16_t foreground, uint16_t background)
{
  return LcdTft_WriteStringScaled(x, y, text, 1U, foreground, background);
}
