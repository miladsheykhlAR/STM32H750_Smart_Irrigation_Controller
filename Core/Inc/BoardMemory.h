#ifndef BOARD_MEMORY_H
#define BOARD_MEMORY_H

#include "main.h"
#include <stddef.h>
#include <stdint.h>

#define BOARD_SDRAM_BASE_ADDRESS 0xD0000000UL
#define BOARD_SDRAM_SIZE_BYTES   (8UL * 1024UL * 1024UL)

/* Initializes and verifies the board's 16-bit FMC SDRAM. */
HAL_StatusTypeDef BoardMemory_Init(void);
HAL_StatusTypeDef BoardMemory_Test(void);
void *BoardMemory_SdramBase(void);
size_t BoardMemory_SdramSize(void);

#endif /* BOARD_MEMORY_H */
