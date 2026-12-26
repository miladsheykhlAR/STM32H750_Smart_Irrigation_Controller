#include "Graphics.h"

#define GRAPHICS_DMA2D_RGB565       2U
#define GRAPHICS_DMA2D_MODE_M2M     0U
#define GRAPHICS_DMA2D_MODE_R2M     3U
#define GRAPHICS_DMA2D_TIMEOUT_MS   1000U
#define GRAPHICS_DMA2D_CLEAR_FLAGS  0x3FU

static uint8_t graphics_ready;

static HAL_StatusTypeDef Graphics_WaitForTransfer(void)
{
  uint32_t start_tick = HAL_GetTick();

  while ((DMA2D->ISR & DMA2D_ISR_TCIF) == 0U)
  {
    if ((DMA2D->ISR & (DMA2D_ISR_TEIF | DMA2D_ISR_CAEIF |
                       DMA2D_ISR_CEIF)) != 0U)
    {
      DMA2D->IFCR = GRAPHICS_DMA2D_CLEAR_FLAGS;
      return HAL_ERROR;
    }
    if ((uint32_t)(HAL_GetTick() - start_tick) >= GRAPHICS_DMA2D_TIMEOUT_MS)
    {
      DMA2D->CR = DMA2D_CR_ABORT;
      DMA2D->IFCR = GRAPHICS_DMA2D_CLEAR_FLAGS;
      return HAL_TIMEOUT;
    }
  }

  DMA2D->IFCR = GRAPHICS_DMA2D_CLEAR_FLAGS;
  return HAL_OK;
}

HAL_StatusTypeDef Graphics_Init(void)
{
  __HAL_RCC_DMA2D_CLK_ENABLE();
  DMA2D->CR = 0U;
  DMA2D->IFCR = GRAPHICS_DMA2D_CLEAR_FLAGS;
  graphics_ready = 1U;
  return HAL_OK;
}

uint8_t Graphics_IsReady(void)
{
  return graphics_ready;
}

HAL_StatusTypeDef Graphics_FillRgb565(uint16_t *destination,
                                      uint16_t destination_stride_pixels,
                                      uint16_t destination_height,
                                      uint16_t x, uint16_t y,
                                      uint16_t width, uint16_t height,
                                      uint16_t color)
{
  if ((graphics_ready == 0U) || (destination == NULL) ||
      (width == 0U) || (height == 0U) ||
      (destination_stride_pixels < ((uint32_t)x + width)) ||
      ((uint32_t)y + height > destination_height))
  {
    return HAL_ERROR;
  }

  DMA2D->CR = (GRAPHICS_DMA2D_MODE_R2M << DMA2D_CR_MODE_Pos);
  DMA2D->OPFCCR = GRAPHICS_DMA2D_RGB565;
  DMA2D->OCOLR = color;
  DMA2D->OMAR = (uint32_t)(uintptr_t)(destination +
      ((uint32_t)y * destination_stride_pixels) + x);
  DMA2D->OOR = destination_stride_pixels - width;
  DMA2D->NLR = ((uint32_t)height << 16) | width;
  DMA2D->IFCR = GRAPHICS_DMA2D_CLEAR_FLAGS;
  DMA2D->CR |= DMA2D_CR_START;
  return Graphics_WaitForTransfer();
}

HAL_StatusTypeDef Graphics_BlitRgb565(const uint16_t *source,
                                      uint16_t source_stride_pixels,
                                      uint16_t source_height,
                                      uint16_t *destination,
                                      uint16_t destination_stride_pixels,
                                      uint16_t destination_height,
                                      uint16_t x, uint16_t y,
                                      uint16_t width, uint16_t height)
{
  if ((graphics_ready == 0U) || (source == NULL) || (destination == NULL) ||
      (width == 0U) || (height == 0U) ||
      (source_stride_pixels < width) || (height > source_height) ||
      (destination_stride_pixels < ((uint32_t)x + width)) ||
      ((uint32_t)y + height > destination_height))
  {
    return HAL_ERROR;
  }

  DMA2D->CR = (GRAPHICS_DMA2D_MODE_M2M << DMA2D_CR_MODE_Pos);
  DMA2D->FGPFCCR = GRAPHICS_DMA2D_RGB565;
  DMA2D->FGMAR = (uint32_t)(uintptr_t)source;
  DMA2D->FGOR = source_stride_pixels - width;
  DMA2D->OPFCCR = GRAPHICS_DMA2D_RGB565;
  DMA2D->OMAR = (uint32_t)(uintptr_t)(destination +
      ((uint32_t)y * destination_stride_pixels) + x);
  DMA2D->OOR = destination_stride_pixels - width;
  DMA2D->NLR = ((uint32_t)height << 16) | width;
  DMA2D->IFCR = GRAPHICS_DMA2D_CLEAR_FLAGS;
  DMA2D->CR |= DMA2D_CR_START;
  return Graphics_WaitForTransfer();
}
