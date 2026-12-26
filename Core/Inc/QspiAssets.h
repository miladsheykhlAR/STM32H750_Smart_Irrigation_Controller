#ifndef QSPI_ASSETS_H
#define QSPI_ASSETS_H

#include "main.h"
#include <stddef.h>
#include <stdint.h>

#define QSPI_ASSETS_CAPACITY_BYTES (64UL * 1024UL * 1024UL)

/* Initializes the board's two parallel 512-Mbit QSPI NOR devices. */
HAL_StatusTypeDef QspiAssets_Init(void);
HAL_StatusTypeDef QspiAssets_Read(uint32_t offset, void *destination,
                                  uint32_t length, uint32_t timeout_ms);
HAL_StatusTypeDef QspiAssets_LoadRgb565(uint32_t flash_offset,
                                        uint16_t *destination,
                                        uint16_t width, uint16_t height,
                                        uint16_t destination_stride_pixels);
uint8_t QspiAssets_IsReady(void);

#endif /* QSPI_ASSETS_H */
