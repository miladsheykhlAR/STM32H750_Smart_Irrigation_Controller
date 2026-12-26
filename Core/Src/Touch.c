#include "Touch.h"
#include "LcdTft.h"
#include <stddef.h>
#include <string.h>

#define TOUCH_REG_MODE              0x00U
#define TOUCH_REG_STATUS            0x02U
#define TOUCH_REG_POINTS            0x03U
#define TOUCH_REG_THRESHOLD         0x80U
#define TOUCH_REG_POWER_MODE        0xA5U
#define TOUCH_REG_FW_VERSION        0xA1U
#define TOUCH_REG_CHIP_ID           0xA8U
#define TOUCH_CHIP_ID_FT5336        0x51U
#define TOUCH_RAW_COORD_MAX         1023U
#define TOUCH_I2C_TIMEOUT_MS        25U
#define TOUCH_DEFAULT_DRAG_THRESHOLD 8U
#define TOUCH_DEFAULT_SWIPE_THRESHOLD 55U
#define TOUCH_DEFAULT_LONG_PRESS_MS 600U
#define TOUCH_DEFAULT_TAP_MAX_MS    350U

static I2C_HandleTypeDef *touch_i2c;
static Touch_Rotation touch_rotation = TOUCH_ROTATION_0;
static Touch_Calibration touch_calibration;
static uint8_t touch_calibration_valid;
static Touch_Point touch_calibration_targets[TOUCH_CALIBRATION_POINT_COUNT];
static Touch_Point touch_calibration_raw[TOUCH_CALIBRATION_POINT_COUNT];
static uint8_t touch_calibration_active;
static uint8_t touch_calibration_target_index;
static uint8_t touch_calibration_target_captured;
static uint8_t touch_calibration_touch_down;
static uint8_t touch_calibration_sample_count;
static uint8_t touch_calibration_restarted;
static uint32_t touch_calibration_x_sum;
static uint32_t touch_calibration_y_sum;
static uint8_t gesture_was_active;
static uint8_t gesture_dragging;
static uint8_t gesture_long_sent;
static Touch_Point gesture_start;
static Touch_Point gesture_last;
static uint32_t gesture_start_tick;
static Touch_DragState touch_drag;
static uint16_t gesture_drag_threshold = TOUCH_DEFAULT_DRAG_THRESHOLD;
static uint16_t gesture_swipe_threshold = TOUCH_DEFAULT_SWIPE_THRESHOLD;
static uint32_t gesture_long_press_ms = TOUCH_DEFAULT_LONG_PRESS_MS;
static uint32_t gesture_tap_max_ms = TOUCH_DEFAULT_TAP_MAX_MS;

static HAL_StatusTypeDef Touch_ReadRegister(uint8_t reg, uint8_t *data,
                                            uint16_t length)
{
  if ((touch_i2c == NULL) || (data == NULL) || (length == 0U))
  {
    return HAL_ERROR;
  }

  return HAL_I2C_Mem_Read(touch_i2c,
                          (uint16_t)(TOUCH_I2C_ADDRESS << 1),
                          reg, I2C_MEMADD_SIZE_8BIT, data, length,
                          TOUCH_I2C_TIMEOUT_MS);
}

static uint16_t Touch_ClampCoordinate(int64_t value, uint16_t limit)
{
  if (value < 0)
  {
    return 0U;
  }
  if (value >= limit)
  {
    return (uint16_t)(limit - 1U);
  }
  return (uint16_t)value;
}

static void Touch_ApplyRotation(Touch_Point *point)
{
  uint16_t x = Touch_ClampCoordinate(point->x, LCDTFT_WIDTH);
  uint16_t y = Touch_ClampCoordinate(point->y, LCDTFT_HEIGHT);

  switch (touch_rotation)
  {
    case TOUCH_ROTATION_90:
      point->x = (uint16_t)(LCDTFT_WIDTH - 1U -
                            ((uint32_t)y * LCDTFT_WIDTH / LCDTFT_HEIGHT));
      point->y = (uint16_t)((uint32_t)x * LCDTFT_HEIGHT / LCDTFT_WIDTH);
      break;
    case TOUCH_ROTATION_180:
      point->x = (uint16_t)(LCDTFT_WIDTH - 1U - x);
      point->y = (uint16_t)(LCDTFT_HEIGHT - 1U - y);
      break;
    case TOUCH_ROTATION_270:
      point->x = (uint16_t)((uint32_t)y * LCDTFT_WIDTH / LCDTFT_HEIGHT);
      point->y = (uint16_t)(LCDTFT_HEIGHT - 1U -
                            ((uint32_t)x * LCDTFT_HEIGHT / LCDTFT_WIDTH));
      break;
    case TOUCH_ROTATION_0:
    default:
      break;
  }

  point->x = Touch_ClampCoordinate(point->x, LCDTFT_WIDTH);
  point->y = Touch_ClampCoordinate(point->y, LCDTFT_HEIGHT);
}

HAL_StatusTypeDef Touch_Init(I2C_HandleTypeDef *i2c)
{
  uint8_t mode = 0U;
  uint8_t chip_id = 0U;

  if ((i2c == NULL) || (i2c->Instance == NULL))
  {
    return HAL_ERROR;
  }

  touch_i2c = i2c;
  touch_rotation = TOUCH_ROTATION_0;
  Touch_ResetCalibration();
  memset(&touch_drag, 0, sizeof(touch_drag));
  gesture_was_active = 0U;
  gesture_dragging = 0U;
  gesture_long_sent = 0U;

  if (HAL_I2C_IsDeviceReady(touch_i2c,
                            (uint16_t)(TOUCH_I2C_ADDRESS << 1),
                            3U, TOUCH_I2C_TIMEOUT_MS) != HAL_OK)
  {
    touch_i2c = NULL;
    return HAL_ERROR;
  }

  if (Touch_ReadRegister(TOUCH_REG_CHIP_ID, &chip_id, 1U) != HAL_OK)
  {
    touch_i2c = NULL;
    return HAL_ERROR;
  }
  if (chip_id != TOUCH_CHIP_ID_FT5336)
  {
    touch_i2c = NULL;
    return HAL_ERROR;
  }

  /* MODE=0 selects normal operating mode. */
  if (HAL_I2C_Mem_Write(touch_i2c,
                        (uint16_t)(TOUCH_I2C_ADDRESS << 1),
                        TOUCH_REG_MODE, I2C_MEMADD_SIZE_8BIT, &mode, 1U,
                        TOUCH_I2C_TIMEOUT_MS) != HAL_OK)
  {
    touch_i2c = NULL;
    return HAL_ERROR;
  }

  return HAL_OK;
}

void Touch_DeInit(void)
{
  touch_i2c = NULL;
  gesture_was_active = 0U;
  gesture_dragging = 0U;
  gesture_long_sent = 0U;
  memset(&touch_drag, 0, sizeof(touch_drag));
}

HAL_StatusTypeDef Touch_GetChipId(uint8_t *chip_id)
{
  if (chip_id == NULL)
  {
    return HAL_ERROR;
  }
  return Touch_ReadRegister(TOUCH_REG_CHIP_ID, chip_id, 1U);
}

HAL_StatusTypeDef Touch_IsTouched(uint8_t *is_touched)
{
  uint8_t status;
  HAL_StatusTypeDef result;

  if (is_touched == NULL)
  {
    return HAL_ERROR;
  }

  result = Touch_ReadRegister(TOUCH_REG_STATUS, &status, 1U);
  if (result == HAL_OK)
  {
    *is_touched = ((status & 0x0FU) != 0U) ? 1U : 0U;
  }
  return result;
}

HAL_StatusTypeDef Touch_GetRawState(Touch_State *state)
{
  uint8_t report[1U + (6U * TOUCH_MAX_POINTS)] = {0};
  uint8_t count;
  uint8_t index;
  HAL_StatusTypeDef result;

  if (state == NULL)
  {
    return HAL_ERROR;
  }
  memset(state, 0, sizeof(*state));

  result = Touch_ReadRegister(TOUCH_REG_STATUS, report, sizeof(report));
  if (result != HAL_OK)
  {
    return result;
  }

  count = (uint8_t)(report[0] & 0x0FU);
  if (count > TOUCH_MAX_POINTS)
  {
    count = TOUCH_MAX_POINTS;
  }

  for (index = 0U; index < count; index++)
  {
    uint8_t base = (uint8_t)(1U + (index * 6U));
    uint8_t xh = report[base];
    uint8_t yh = report[base + 2U];
    Touch_Point *point = &state->points[index];

    point->x = (uint16_t)((((uint16_t)xh & 0x0FU) << 8) | report[base + 1U]);
    point->y = (uint16_t)((((uint16_t)yh & 0x0FU) << 8) | report[base + 3U]);
    point->event = (uint8_t)(xh >> 6);
    point->id = (uint8_t)(yh >> 4);
    point->weight = report[base + 4U];
    point->area = (uint8_t)(report[base + 5U] >> 4);

  }

  state->count = count;
  state->timestamp_ms = HAL_GetTick();
  return HAL_OK;
}

HAL_StatusTypeDef Touch_GetState(Touch_State *state)
{
  uint8_t index;
  HAL_StatusTypeDef result = Touch_GetRawState(state);

  if (result != HAL_OK)
  {
    return result;
  }
  for (index = 0U; index < state->count; index++)
  {
    if (touch_calibration_valid != 0U)
    {
      (void)Touch_ApplyCalibration(&state->points[index]);
    }
    else
    {
      Touch_ApplyRotation(&state->points[index]);
    }
  }
  return HAL_OK;
}

HAL_StatusTypeDef Touch_GetPoint(const Touch_State *state, uint8_t index,
                                 Touch_Point *point)
{
  if ((state == NULL) || (point == NULL) || (index >= state->count) ||
      (index >= TOUCH_MAX_POINTS))
  {
    return HAL_ERROR;
  }
  *point = state->points[index];
  return HAL_OK;
}

HAL_StatusTypeDef Touch_GetSingle(const Touch_State *state, Touch_Point *point)
{
  return Touch_GetPoint(state, 0U, point);
}

HAL_StatusTypeDef Touch_GetTwo(const Touch_State *state, Touch_Point *point1,
                               Touch_Point *point2)
{
  if ((state == NULL) || (state->count < 2U))
  {
    return HAL_ERROR;
  }
  if ((Touch_GetPoint(state, 0U, point1) != HAL_OK) ||
      (Touch_GetPoint(state, 1U, point2) != HAL_OK))
  {
    return HAL_ERROR;
  }
  return HAL_OK;
}

HAL_StatusTypeDef Touch_GetThree(const Touch_State *state, Touch_Point *point1,
                                 Touch_Point *point2, Touch_Point *point3)
{
  if ((state == NULL) || (state->count < 3U))
  {
    return HAL_ERROR;
  }
  if ((Touch_GetPoint(state, 0U, point1) != HAL_OK) ||
      (Touch_GetPoint(state, 1U, point2) != HAL_OK) ||
      (Touch_GetPoint(state, 2U, point3) != HAL_OK))
  {
    return HAL_ERROR;
  }
  return HAL_OK;
}

void Touch_SetRotation(Touch_Rotation rotation)
{
  if (rotation <= TOUCH_ROTATION_270)
  {
    touch_rotation = rotation;
  }
}

void Touch_ResetCalibration(void)
{
  memset(&touch_calibration, 0, sizeof(touch_calibration));
  touch_calibration_valid = 0U;
}

HAL_StatusTypeDef Touch_SetCalibration(const Touch_Calibration *calibration)
{
  if ((calibration == NULL) ||
      (calibration->x_scale_q16 > (8 * 65536)) ||
      (calibration->x_scale_q16 < (-8 * 65536)) ||
      (calibration->x_y_scale_q16 > (8 * 65536)) ||
      (calibration->x_y_scale_q16 < (-8 * 65536)) ||
      (calibration->y_x_scale_q16 > (8 * 65536)) ||
      (calibration->y_x_scale_q16 < (-8 * 65536)) ||
      (calibration->y_scale_q16 > (8 * 65536)) ||
      (calibration->y_scale_q16 < (-8 * 65536)) ||
      (calibration->x_offset_q16 > (8192 * 65536LL)) ||
      (calibration->x_offset_q16 < (-8192 * 65536LL)) ||
      (calibration->y_offset_q16 > (8192 * 65536LL)) ||
      (calibration->y_offset_q16 < (-8192 * 65536LL)))
  {
    return HAL_ERROR;
  }
  touch_calibration = *calibration;
  touch_calibration_valid = 1U;
  return HAL_OK;
}

HAL_StatusTypeDef Touch_GetCalibration(Touch_Calibration *calibration)
{
  if ((calibration == NULL) || (touch_calibration_valid == 0U))
  {
    return HAL_ERROR;
  }
  *calibration = touch_calibration;
  return HAL_OK;
}

HAL_StatusTypeDef Touch_Calibrate3Point(const Touch_Point raw[3],
                                        const Touch_Point screen[3])
{
  int64_t x1, x2, x3, y1, y2, y3;
  int64_t denominator;
  int64_t a_num, b_num, c_num;
  int64_t d_num, e_num, f_num;
  int64_t coefficients[6];
  Touch_Calibration calibration;
  uint8_t index;

  if ((raw == NULL) || (screen == NULL))
  {
    return HAL_ERROR;
  }
  for (index = 0U; index < 3U; index++)
  {
    if ((screen[index].x >= LCDTFT_WIDTH) ||
        (screen[index].y >= LCDTFT_HEIGHT))
    {
      return HAL_ERROR;
    }
  }

  x1 = raw[0].x; x2 = raw[1].x; x3 = raw[2].x;
  y1 = raw[0].y; y2 = raw[1].y; y3 = raw[2].y;
  denominator = x1 * (y2 - y3) + x2 * (y3 - y1) + x3 * (y1 - y2);
  if ((denominator > -4) && (denominator < 4))
  {
    return HAL_ERROR;
  }

  a_num = (int64_t)screen[0].x * (y2 - y3) +
          (int64_t)screen[1].x * (y3 - y1) +
          (int64_t)screen[2].x * (y1 - y2);
  b_num = (int64_t)screen[0].x * (x3 - x2) +
          (int64_t)screen[1].x * (x1 - x3) +
          (int64_t)screen[2].x * (x2 - x1);
  c_num = (int64_t)screen[0].x * (x2 * y3 - x3 * y2) +
          (int64_t)screen[1].x * (x3 * y1 - x1 * y3) +
          (int64_t)screen[2].x * (x1 * y2 - x2 * y1);
  d_num = (int64_t)screen[0].y * (y2 - y3) +
          (int64_t)screen[1].y * (y3 - y1) +
          (int64_t)screen[2].y * (y1 - y2);
  e_num = (int64_t)screen[0].y * (x3 - x2) +
          (int64_t)screen[1].y * (x1 - x3) +
          (int64_t)screen[2].y * (x2 - x1);
  f_num = (int64_t)screen[0].y * (x2 * y3 - x3 * y2) +
          (int64_t)screen[1].y * (x3 * y1 - x1 * y3) +
          (int64_t)screen[2].y * (x1 * y2 - x2 * y1);

  coefficients[0] = (a_num * 65536LL) / denominator;
  coefficients[1] = (b_num * 65536LL) / denominator;
  coefficients[2] = (c_num * 65536LL) / denominator;
  coefficients[3] = (d_num * 65536LL) / denominator;
  coefficients[4] = (e_num * 65536LL) / denominator;
  coefficients[5] = (f_num * 65536LL) / denominator;
  for (index = 0U; index < 6U; index++)
  {
    if ((coefficients[index] > INT32_MAX) || (coefficients[index] < INT32_MIN))
    {
      return HAL_ERROR;
    }
  }
  calibration.x_scale_q16 = (int32_t)coefficients[0];
  calibration.x_y_scale_q16 = (int32_t)coefficients[1];
  calibration.x_offset_q16 = (int32_t)coefficients[2];
  calibration.y_x_scale_q16 = (int32_t)coefficients[3];
  calibration.y_scale_q16 = (int32_t)coefficients[4];
  calibration.y_offset_q16 = (int32_t)coefficients[5];
  return Touch_SetCalibration(&calibration);
}

static HAL_StatusTypeDef Touch_SolveCalibration(const double matrix[3][3],
                                                const double values[3],
                                                double result[3])
{
  double work[3][4];
  uint8_t row;
  uint8_t column;
  uint8_t pivot;

  for (row = 0U; row < 3U; row++)
  {
    for (column = 0U; column < 3U; column++)
    {
      work[row][column] = matrix[row][column];
    }
    work[row][3] = values[row];
  }

  for (pivot = 0U; pivot < 3U; pivot++)
  {
    uint8_t best = pivot;
    double magnitude = (work[pivot][pivot] < 0.0) ?
                       -work[pivot][pivot] : work[pivot][pivot];
    for (row = (uint8_t)(pivot + 1U); row < 3U; row++)
    {
      double candidate = (work[row][pivot] < 0.0) ?
                         -work[row][pivot] : work[row][pivot];
      if (candidate > magnitude)
      {
        magnitude = candidate;
        best = row;
      }
    }
    if (magnitude < 1.0e-9)
    {
      return HAL_ERROR;
    }
    if (best != pivot)
    {
      for (column = pivot; column < 4U; column++)
      {
        double swap = work[pivot][column];
        work[pivot][column] = work[best][column];
        work[best][column] = swap;
      }
    }

    {
      double divisor = work[pivot][pivot];
      for (column = pivot; column < 4U; column++)
      {
        work[pivot][column] /= divisor;
      }
    }

    for (row = 0U; row < 3U; row++)
    {
      if (row != pivot)
      {
        double factor = work[row][pivot];
        for (column = pivot; column < 4U; column++)
        {
          work[row][column] -= factor * work[pivot][column];
        }
      }
    }
  }

  for (row = 0U; row < 3U; row++)
  {
    result[row] = work[row][3];
  }
  return HAL_OK;
}

HAL_StatusTypeDef Touch_Calibrate4Point(const Touch_Point raw[4],
                                        const Touch_Point screen[4])
{
  double matrix[3][3] = {{0.0}};
  double rhs_x[3] = {0.0, 0.0, 0.0};
  double rhs_y[3] = {0.0, 0.0, 0.0};
  double x_coefficients[3];
  double y_coefficients[3];
  Touch_Calibration calibration;
  uint8_t index;

  if ((raw == NULL) || (screen == NULL))
  {
    return HAL_ERROR;
  }

  for (index = 0U; index < 4U; index++)
  {
    double x = raw[index].x;
    double y = raw[index].y;
    double screen_x = screen[index].x;
    double screen_y = screen[index].y;

    if ((raw[index].x > TOUCH_RAW_COORD_MAX) ||
        (raw[index].y > TOUCH_RAW_COORD_MAX) ||
        (screen[index].x >= LCDTFT_WIDTH) ||
        (screen[index].y >= LCDTFT_HEIGHT))
    {
      return HAL_ERROR;
    }
    matrix[0][0] += x * x;
    matrix[0][1] += x * y;
    matrix[0][2] += x;
    matrix[1][1] += y * y;
    matrix[1][2] += y;
    matrix[2][2] += 1.0;
    rhs_x[0] += x * screen_x;
    rhs_x[1] += y * screen_x;
    rhs_x[2] += screen_x;
    rhs_y[0] += x * screen_y;
    rhs_y[1] += y * screen_y;
    rhs_y[2] += screen_y;
  }
  matrix[1][0] = matrix[0][1];
  matrix[2][0] = matrix[0][2];
  matrix[2][1] = matrix[1][2];

  if ((Touch_SolveCalibration(matrix, rhs_x, x_coefficients) != HAL_OK) ||
      (Touch_SolveCalibration(matrix, rhs_y, y_coefficients) != HAL_OK))
  {
    return HAL_ERROR;
  }

  if ((x_coefficients[0] > 8.0) || (x_coefficients[0] < -8.0) ||
      (x_coefficients[1] > 8.0) || (x_coefficients[1] < -8.0) ||
      (x_coefficients[2] > 8192.0) || (x_coefficients[2] < -8192.0) ||
      (y_coefficients[0] > 8.0) || (y_coefficients[0] < -8.0) ||
      (y_coefficients[1] > 8.0) || (y_coefficients[1] < -8.0) ||
      (y_coefficients[2] > 8192.0) || (y_coefficients[2] < -8192.0))
  {
    return HAL_ERROR;
  }

  calibration.x_scale_q16 = (int32_t)(x_coefficients[0] * 65536.0);
  calibration.x_y_scale_q16 = (int32_t)(x_coefficients[1] * 65536.0);
  calibration.x_offset_q16 = (int32_t)(x_coefficients[2] * 65536.0);
  calibration.y_x_scale_q16 = (int32_t)(y_coefficients[0] * 65536.0);
  calibration.y_scale_q16 = (int32_t)(y_coefficients[1] * 65536.0);
  calibration.y_offset_q16 = (int32_t)(y_coefficients[2] * 65536.0);
  return Touch_SetCalibration(&calibration);
}

HAL_StatusTypeDef Touch_CalibrationBegin(
    const Touch_Point screen_targets[TOUCH_CALIBRATION_POINT_COUNT])
{
  uint8_t index;

  if (screen_targets == NULL)
  {
    return HAL_ERROR;
  }
  for (index = 0U; index < TOUCH_CALIBRATION_POINT_COUNT; index++)
  {
    if ((screen_targets[index].x >= LCDTFT_WIDTH) ||
        (screen_targets[index].y >= LCDTFT_HEIGHT))
    {
      return HAL_ERROR;
    }
    touch_calibration_targets[index] = screen_targets[index];
  }

  memset(touch_calibration_raw, 0, sizeof(touch_calibration_raw));
  touch_calibration_target_index = 0U;
  touch_calibration_target_captured = 0U;
  touch_calibration_touch_down = 0U;
  touch_calibration_sample_count = 0U;
  touch_calibration_x_sum = 0U;
  touch_calibration_y_sum = 0U;
  touch_calibration_restarted = 0U;
  touch_calibration_active = 1U;
  Touch_ResetCalibration();
  return HAL_OK;
}

HAL_StatusTypeDef Touch_CalibrationPoll(Touch_CalibrationProgress *progress)
{
  Touch_State state;
  HAL_StatusTypeDef status;

  if ((progress == NULL) || (touch_calibration_active == 0U))
  {
    return HAL_ERROR;
  }

  touch_calibration_restarted = 0U;
  status = Touch_GetRawState(&state);
  if (status != HAL_OK)
  {
    return status;
  }

  if (state.count == 0U)
  {
    uint8_t target_finished = touch_calibration_target_captured;
    touch_calibration_touch_down = 0U;
    touch_calibration_sample_count = 0U;
    touch_calibration_x_sum = 0U;
    touch_calibration_y_sum = 0U;
    touch_calibration_target_captured = 0U;

    if (target_finished != 0U)
    {
      touch_calibration_target_index++;
      if (touch_calibration_target_index >= TOUCH_CALIBRATION_POINT_COUNT)
      {
        if (Touch_Calibrate4Point(touch_calibration_raw,
                                  touch_calibration_targets) == HAL_OK)
        {
          touch_calibration_active = 0U;
        }
        else
        {
          touch_calibration_target_index = 0U;
          touch_calibration_restarted = 1U;
        }
      }
    }
  }
  else if (touch_calibration_target_captured == 0U)
  {
    if (touch_calibration_touch_down == 0U)
    {
      touch_calibration_touch_down = 1U;
      touch_calibration_sample_count = 0U;
      touch_calibration_x_sum = 0U;
      touch_calibration_y_sum = 0U;
    }

    if ((state.points[0].x > TOUCH_RAW_COORD_MAX) ||
        (state.points[0].y > TOUCH_RAW_COORD_MAX))
    {
      touch_calibration_sample_count = 0U;
      touch_calibration_x_sum = 0U;
      touch_calibration_y_sum = 0U;
    }
    else if (touch_calibration_sample_count < 4U)
    {
      touch_calibration_x_sum += state.points[0].x;
      touch_calibration_y_sum += state.points[0].y;
      touch_calibration_sample_count++;

      if (touch_calibration_sample_count == 4U)
      {
        touch_calibration_raw[touch_calibration_target_index] =
            state.points[0];
        touch_calibration_raw[touch_calibration_target_index].x =
            (uint16_t)(touch_calibration_x_sum / 4U);
        touch_calibration_raw[touch_calibration_target_index].y =
            (uint16_t)(touch_calibration_y_sum / 4U);
        touch_calibration_target_captured = 1U;
      }
    }
  }

  progress->target_index = touch_calibration_target_index;
  progress->target_captured = touch_calibration_target_captured;
  progress->complete = (touch_calibration_active == 0U) ? 1U : 0U;
  progress->restarted = touch_calibration_restarted;
  progress->target = touch_calibration_targets[
      (touch_calibration_target_index < TOUCH_CALIBRATION_POINT_COUNT) ?
      touch_calibration_target_index : (TOUCH_CALIBRATION_POINT_COUNT - 1U)];
  progress->raw = touch_calibration_raw[
      (touch_calibration_target_index < TOUCH_CALIBRATION_POINT_COUNT) ?
      touch_calibration_target_index : (TOUCH_CALIBRATION_POINT_COUNT - 1U)];
  return HAL_OK;
}

HAL_StatusTypeDef Touch_ApplyCalibration(Touch_Point *point)
{
  int64_t x;
  int64_t y;

  if ((point == NULL) || (touch_calibration_valid == 0U))
  {
    return HAL_ERROR;
  }

  x = ((int64_t)touch_calibration.x_scale_q16 * point->x +
       (int64_t)touch_calibration.x_y_scale_q16 * point->y +
       touch_calibration.x_offset_q16) >> 16;
  y = ((int64_t)touch_calibration.y_x_scale_q16 * point->x +
       (int64_t)touch_calibration.y_scale_q16 * point->y +
       touch_calibration.y_offset_q16) >> 16;
  point->x = Touch_ClampCoordinate(x, LCDTFT_WIDTH);
  point->y = Touch_ClampCoordinate(y, LCDTFT_HEIGHT);
  return HAL_OK;
}

HAL_StatusTypeDef Touch_SetThreshold(uint8_t threshold)
{
  if (touch_i2c == NULL)
  {
    return HAL_ERROR;
  }
  return HAL_I2C_Mem_Write(touch_i2c,
                           (uint16_t)(TOUCH_I2C_ADDRESS << 1),
                           TOUCH_REG_THRESHOLD, I2C_MEMADD_SIZE_8BIT,
                           &threshold, 1U, TOUCH_I2C_TIMEOUT_MS);
}

HAL_StatusTypeDef Touch_GetThreshold(uint8_t *threshold)
{
  return Touch_ReadRegister(TOUCH_REG_THRESHOLD, threshold, 1U);
}

HAL_StatusTypeDef Touch_SetPowerMode(Touch_PowerMode mode)
{
  uint8_t value = (uint8_t)mode;

  if (((uint32_t)mode > (uint32_t)TOUCH_POWER_HIBERNATE) ||
      (touch_i2c == NULL))
  {
    return HAL_ERROR;
  }
  return HAL_I2C_Mem_Write(touch_i2c,
                           (uint16_t)(TOUCH_I2C_ADDRESS << 1),
                           TOUCH_REG_POWER_MODE, I2C_MEMADD_SIZE_8BIT,
                           &value, 1U, TOUCH_I2C_TIMEOUT_MS);
}

HAL_StatusTypeDef Touch_GetFirmwareVersion(uint16_t *version)
{
  uint8_t value[2];
  HAL_StatusTypeDef result;

  if (version == NULL)
  {
    return HAL_ERROR;
  }
  result = Touch_ReadRegister(TOUCH_REG_FW_VERSION, value, sizeof(value));
  if (result == HAL_OK)
  {
    *version = (uint16_t)(((uint16_t)value[0] << 8) | value[1]);
  }
  return result;
}

void Touch_SetGestureThresholds(uint16_t drag_pixels, uint16_t swipe_pixels,
                                uint32_t long_press_ms, uint32_t tap_max_ms)
{
  if ((drag_pixels > 0U) && (drag_pixels <= INT16_MAX))
  {
    gesture_drag_threshold = drag_pixels;
  }
  if ((swipe_pixels > 0U) && (swipe_pixels <= INT16_MAX))
  {
    gesture_swipe_threshold = swipe_pixels;
  }
  if (long_press_ms > 0U)
  {
    gesture_long_press_ms = long_press_ms;
  }
  if (tap_max_ms > 0U)
  {
    gesture_tap_max_ms = tap_max_ms;
  }
}

static int16_t Touch_Delta(uint16_t current, uint16_t start)
{
  int32_t delta = (int32_t)current - start;
  if (delta > INT16_MAX)
  {
    delta = INT16_MAX;
  }
  else if (delta < INT16_MIN)
  {
    delta = INT16_MIN;
  }
  return (int16_t)delta;
}

HAL_StatusTypeDef Touch_Update(Touch_Gesture *gesture)
{
  Touch_State state;
  Touch_Point point;
  uint32_t now;
  int16_t dx;
  int16_t dy;

  if ((gesture == NULL) || (Touch_GetState(&state) != HAL_OK))
  {
    return HAL_ERROR;
  }
  memset(gesture, 0, sizeof(*gesture));
  gesture->type = TOUCH_GESTURE_NONE;
  gesture->touch_count = state.count;
  now = state.timestamp_ms;

  if (state.count > 1U)
  {
    if (gesture_was_active == 0U)
    {
      gesture_start = state.points[0];
      gesture_start_tick = now;
      gesture_dragging = 0U;
      gesture_long_sent = 0U;
    }
    gesture->type = TOUCH_GESTURE_MULTI_TOUCH;
    gesture->point = state.points[0];
    gesture_was_active = 1U;
    gesture_last = state.points[0];
    return HAL_OK;
  }

  if (state.count == 1U)
  {
    point = state.points[0];
    gesture->point = point;
    if (gesture_was_active == 0U)
    {
      gesture_start = point;
      gesture_last = point;
      gesture_start_tick = now;
      gesture_was_active = 1U;
      gesture_dragging = 0U;
      gesture_long_sent = 0U;
      touch_drag.active = 1U;
      touch_drag.started = 0U;
      touch_drag.released = 0U;
      touch_drag.start = point;
      touch_drag.current = point;
      touch_drag.delta_x = 0;
      touch_drag.delta_y = 0;
      gesture->type = TOUCH_GESTURE_DOWN;
      return HAL_OK;
    }

    dx = Touch_Delta(point.x, gesture_start.x);
    dy = Touch_Delta(point.y, gesture_start.y);
    gesture->delta_x = dx;
    gesture->delta_y = dy;
    gesture->duration_ms = now - gesture_start_tick;
    gesture_last = point;
    touch_drag.current = point;
    touch_drag.delta_x = dx;
    touch_drag.delta_y = dy;
    touch_drag.active = 1U;
    touch_drag.released = 0U;

    if ((gesture_dragging == 0U) &&
        ((dx >= (int16_t)gesture_drag_threshold) ||
         (dx <= -(int16_t)gesture_drag_threshold) ||
         (dy >= (int16_t)gesture_drag_threshold) ||
         (dy <= -(int16_t)gesture_drag_threshold)))
    {
      gesture_dragging = 1U;
      touch_drag.started = 1U;
      gesture->type = TOUCH_GESTURE_DRAG_START;
    }
    else if (gesture_dragging != 0U)
    {
      touch_drag.started = 0U;
      gesture->type = TOUCH_GESTURE_DRAG_MOVE;
    }
    else if ((gesture_long_sent == 0U) &&
             (gesture->duration_ms >= gesture_long_press_ms))
    {
      gesture_long_sent = 1U;
      gesture->type = TOUCH_GESTURE_LONG_PRESS;
    }
    else
    {
      gesture->type = TOUCH_GESTURE_MOVE;
    }
    return HAL_OK;
  }

  if (gesture_was_active != 0U)
  {
    dx = Touch_Delta(gesture_last.x, gesture_start.x);
    dy = Touch_Delta(gesture_last.y, gesture_start.y);
    gesture->point = gesture_last;
    gesture->delta_x = dx;
    gesture->delta_y = dy;
    gesture->duration_ms = now - gesture_start_tick;
    touch_drag.current = gesture_last;
    touch_drag.delta_x = dx;
    touch_drag.delta_y = dy;
    touch_drag.active = 0U;
    touch_drag.released = gesture_dragging;
    touch_drag.started = 0U;

    if (gesture_dragging != 0U)
    {
      gesture->type = TOUCH_GESTURE_DRAG_END;
    }
    else if ((dx <= -(int16_t)gesture_swipe_threshold) ||
             (dx >= (int16_t)gesture_swipe_threshold) ||
             (dy <= -(int16_t)gesture_swipe_threshold) ||
             (dy >= (int16_t)gesture_swipe_threshold))
    {
      if ((dx < 0) && (dx <= dy) &&
          (dx <= -(int16_t)gesture_swipe_threshold))
      {
        gesture->type = TOUCH_GESTURE_SWIPE_LEFT;
      }
      else if ((dx > 0) && (dx >= -dy) &&
               (dx >= (int16_t)gesture_swipe_threshold))
      {
        gesture->type = TOUCH_GESTURE_SWIPE_RIGHT;
      }
      else if (dy < 0)
      {
        gesture->type = TOUCH_GESTURE_SWIPE_UP;
      }
      else
      {
        gesture->type = TOUCH_GESTURE_SWIPE_DOWN;
      }
    }
    else if (gesture->duration_ms <= gesture_tap_max_ms)
    {
      gesture->type = TOUCH_GESTURE_TAP;
    }
    else
    {
      gesture->type = TOUCH_GESTURE_UP;
    }

    gesture_was_active = 0U;
    gesture_dragging = 0U;
    gesture_long_sent = 0U;
    return HAL_OK;
  }

  touch_drag.active = 0U;
  touch_drag.started = 0U;
  touch_drag.released = 0U;
  return HAL_OK;
}

HAL_StatusTypeDef Touch_GetDragState(Touch_DragState *drag)
{
  if (drag == NULL)
  {
    return HAL_ERROR;
  }
  *drag = touch_drag;
  return HAL_OK;
}
