#ifndef GRAPHICS_H
#define GRAPHICS_H

#include "main.h"
#include <stdint.h>

HAL_StatusTypeDef Graphics_Init(void);
uint8_t Graphics_IsReady(void);
HAL_StatusTypeDef Graphics_FillRgb565(uint16_t *destination,
                                      uint16_t destination_stride_pixels,
                                      uint16_t destination_height,
                                      uint16_t x, uint16_t y,
                                      uint16_t width, uint16_t height,
                                      uint16_t color);
HAL_StatusTypeDef Graphics_BlitRgb565(const uint16_t *source,
                                      uint16_t source_stride_pixels,
                                      uint16_t source_height,
                                      uint16_t *destination,
                                      uint16_t destination_stride_pixels,
                                      uint16_t destination_height,
                                      uint16_t x, uint16_t y,
                                      uint16_t width, uint16_t height);

#endif /* GRAPHICS_H */
