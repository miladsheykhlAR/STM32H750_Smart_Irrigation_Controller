#include "BoardMemory.h"

#define BOARD_SDRAM_REFRESH_COUNT 1855U
#define BOARD_SDRAM_TIMEOUT_MS    1000U

static SDRAM_HandleTypeDef board_sdram;

static HAL_StatusTypeDef BoardMemory_SendSdramCommand(uint32_t mode,
                                                       uint32_t auto_refresh,
                                                       uint32_t mode_register)
{
  FMC_SDRAM_CommandTypeDef command = {0};

  command.CommandMode = mode;
  command.CommandTarget = FMC_SDRAM_CMD_TARGET_BANK2;
  command.AutoRefreshNumber = auto_refresh;
  command.ModeRegisterDefinition = mode_register;
  return HAL_SDRAM_SendCommand(&board_sdram, &command,
                               BOARD_SDRAM_TIMEOUT_MS);
}

HAL_StatusTypeDef BoardMemory_Init(void)
{
  FMC_SDRAM_TimingTypeDef timing = {0};
  uint32_t mode_register;

  board_sdram.Instance = FMC_SDRAM_DEVICE;
  board_sdram.Init.SDBank = FMC_SDRAM_BANK2;
  board_sdram.Init.ColumnBitsNumber = FMC_SDRAM_COLUMN_BITS_NUM_8;
  board_sdram.Init.RowBitsNumber = FMC_SDRAM_ROW_BITS_NUM_12;
  board_sdram.Init.MemoryDataWidth = FMC_SDRAM_MEM_BUS_WIDTH_16;
  board_sdram.Init.InternalBankNumber = FMC_SDRAM_INTERN_BANKS_NUM_4;
  board_sdram.Init.CASLatency = FMC_SDRAM_CAS_LATENCY_3;
  board_sdram.Init.WriteProtection = FMC_SDRAM_WRITE_PROTECTION_DISABLE;
  board_sdram.Init.SDClockPeriod = FMC_SDRAM_CLOCK_PERIOD_2;
  board_sdram.Init.ReadBurst = FMC_SDRAM_RBURST_ENABLE;
  board_sdram.Init.ReadPipeDelay = FMC_SDRAM_RPIPE_DELAY_0;

  timing.LoadToActiveDelay = 2U;
  timing.ExitSelfRefreshDelay = 7U;
  timing.SelfRefreshTime = 4U;
  timing.RowCycleDelay = 7U;
  timing.WriteRecoveryTime = 2U;
  timing.RPDelay = 2U;
  timing.RCDDelay = 2U;

  if (HAL_SDRAM_Init(&board_sdram, &timing) != HAL_OK)
  {
    return HAL_ERROR;
  }

  if (BoardMemory_SendSdramCommand(FMC_SDRAM_CMD_CLK_ENABLE, 1U, 0U) != HAL_OK)
  {
    return HAL_ERROR;
  }
  HAL_Delay(1U);

  if (BoardMemory_SendSdramCommand(FMC_SDRAM_CMD_PALL, 1U, 0U) != HAL_OK)
  {
    return HAL_ERROR;
  }
  if (BoardMemory_SendSdramCommand(FMC_SDRAM_CMD_AUTOREFRESH_MODE,
                                   8U, 0U) != HAL_OK)
  {
    return HAL_ERROR;
  }

  /* BL=1, sequential burst, CAS=3, standard mode, single write burst. */
  mode_register = 0x0230U;
  if (BoardMemory_SendSdramCommand(FMC_SDRAM_CMD_LOAD_MODE, 1U,
                                   mode_register) != HAL_OK)
  {
    return HAL_ERROR;
  }
  if (HAL_SDRAM_ProgramRefreshRate(&board_sdram,
                                   BOARD_SDRAM_REFRESH_COUNT) != HAL_OK)
  {
    return HAL_ERROR;
  }

  return BoardMemory_Test();
}

HAL_StatusTypeDef BoardMemory_Test(void)
{
  volatile uint32_t *first = (volatile uint32_t *)BOARD_SDRAM_BASE_ADDRESS;
  volatile uint32_t *last = (volatile uint32_t *)(BOARD_SDRAM_BASE_ADDRESS +
                                                   BOARD_SDRAM_SIZE_BYTES - 4U);
  const uint32_t first_pattern = 0xA55A3CC3U;
  const uint32_t last_pattern = 0x5AA5C33CU;

  first[0] = first_pattern;
  *last = last_pattern;
  __DSB();
  if ((first[0] != first_pattern) || (*last != last_pattern))
  {
    return HAL_ERROR;
  }

  first[0] = ~first_pattern;
  *last = ~last_pattern;
  __DSB();
  if ((first[0] != ~first_pattern) || (*last != ~last_pattern))
  {
    return HAL_ERROR;
  }
  return HAL_OK;
}

void *BoardMemory_SdramBase(void)
{
  return (void *)BOARD_SDRAM_BASE_ADDRESS;
}

size_t BoardMemory_SdramSize(void)
{
  return (size_t)BOARD_SDRAM_SIZE_BYTES;
}
