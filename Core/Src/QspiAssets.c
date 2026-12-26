#include "QspiAssets.h"
#include <string.h>

#define QSPI_FAST_READ_4BYTE_OPCODE 0x0CU
#define QSPI_FAST_READ_DUMMY_CYCLES 8U

static QSPI_HandleTypeDef qspi_assets_handle;
static uint8_t qspi_assets_ready;

HAL_StatusTypeDef QspiAssets_Init(void)
{
  memset(&qspi_assets_handle, 0, sizeof(qspi_assets_handle));
  qspi_assets_handle.Instance = QUADSPI;
  qspi_assets_handle.Init.ClockPrescaler = 3U; /* 60 MHz from 240 MHz HCLK. */
  qspi_assets_handle.Init.FifoThreshold = 4U;
  qspi_assets_handle.Init.SampleShifting = QSPI_SAMPLE_SHIFTING_HALFCYCLE;
  qspi_assets_handle.Init.FlashSize = 25U; /* 64 MiB per dual-parallel pair. */
  qspi_assets_handle.Init.ChipSelectHighTime = QSPI_CS_HIGH_TIME_4_CYCLE;
  qspi_assets_handle.Init.ClockMode = QSPI_CLOCK_MODE_0;
  qspi_assets_handle.Init.FlashID = QSPI_FLASH_ID_1;
  qspi_assets_handle.Init.DualFlash = QSPI_DUALFLASH_ENABLE;

  qspi_assets_ready = (HAL_QSPI_Init(&qspi_assets_handle) == HAL_OK) ? 1U : 0U;
  return qspi_assets_ready ? HAL_OK : HAL_ERROR;
}

HAL_StatusTypeDef QspiAssets_Read(uint32_t offset, void *destination,
                                  uint32_t length, uint32_t timeout_ms)
{
  QSPI_CommandTypeDef command = {0};

  if ((qspi_assets_ready == 0U) || (destination == NULL) || (length == 0U) ||
      (offset >= QSPI_ASSETS_CAPACITY_BYTES) ||
      (length > (QSPI_ASSETS_CAPACITY_BYTES - offset)))
  {
    return HAL_ERROR;
  }

  command.InstructionMode = QSPI_INSTRUCTION_1_LINE;
  /* The board uses MT25TL01G devices. Use the supported 4-byte fast-read
   * instruction used by ST's component driver (opcode 0x0C). */
  command.Instruction = QSPI_FAST_READ_4BYTE_OPCODE;
  command.AddressMode = QSPI_ADDRESS_1_LINE;
  command.AddressSize = QSPI_ADDRESS_32_BITS;
  command.Address = offset;
  command.AlternateByteMode = QSPI_ALTERNATE_BYTES_NONE;
  command.DataMode = QSPI_DATA_1_LINE;
  command.DummyCycles = QSPI_FAST_READ_DUMMY_CYCLES;
  command.NbData = length;
  command.DdrMode = QSPI_DDR_MODE_DISABLE;
  command.DdrHoldHalfCycle = QSPI_DDR_HHC_ANALOG_DELAY;
  command.SIOOMode = QSPI_SIOO_INST_EVERY_CMD;

  if (HAL_QSPI_Command(&qspi_assets_handle, &command, timeout_ms) != HAL_OK)
  {
    return HAL_ERROR;
  }
  return HAL_QSPI_Receive(&qspi_assets_handle, (uint8_t *)destination,
                          timeout_ms);
}

HAL_StatusTypeDef QspiAssets_LoadRgb565(uint32_t flash_offset,
                                        uint16_t *destination,
                                        uint16_t width, uint16_t height,
                                        uint16_t destination_stride_pixels)
{
  uint16_t row;
  uint32_t row_bytes;

  if ((destination == NULL) || (width == 0U) || (height == 0U) ||
      (destination_stride_pixels < width))
  {
    return HAL_ERROR;
  }
  row_bytes = (uint32_t)width * sizeof(uint16_t);
  if ((uint64_t)flash_offset + ((uint64_t)row_bytes * height) >
      QSPI_ASSETS_CAPACITY_BYTES)
  {
    return HAL_ERROR;
  }

  for (row = 0U; row < height; row++)
  {
    uint32_t row_offset = flash_offset + ((uint32_t)row * row_bytes);
    uint16_t *row_destination = destination +
                                ((uint32_t)row * destination_stride_pixels);
    if (QspiAssets_Read(row_offset, row_destination, row_bytes, 1000U) != HAL_OK)
    {
      return HAL_ERROR;
    }
  }
  return HAL_OK;
}

uint8_t QspiAssets_IsReady(void)
{
  return qspi_assets_ready;
}
