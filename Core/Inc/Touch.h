#ifndef TOUCH_H
#define TOUCH_H

#include "main.h"

#define TOUCH_MAX_POINTS 5U
#define TOUCH_I2C_ADDRESS 0x38U
#define TOUCH_CALIBRATION_POINT_COUNT 4U

typedef enum
{
  TOUCH_ROTATION_0 = 0,
  TOUCH_ROTATION_90,
  TOUCH_ROTATION_180,
  TOUCH_ROTATION_270
} Touch_Rotation;

typedef enum
{
  TOUCH_EVENT_DOWN = 0,
  TOUCH_EVENT_UP = 1,
  TOUCH_EVENT_CONTACT = 2,
  TOUCH_EVENT_NONE = 3
} Touch_PointEvent;

typedef struct
{
  uint16_t x;
  uint16_t y;
  uint8_t id;
  uint8_t event;
  uint8_t weight;
  uint8_t area;
} Touch_Point;

typedef struct
{
  uint8_t count;
  Touch_Point points[TOUCH_MAX_POINTS];
  uint32_t timestamp_ms;
} Touch_State;

typedef struct
{
  int32_t x_scale_q16;
  int32_t x_y_scale_q16;
  int32_t x_offset_q16;
  int32_t y_x_scale_q16;
  int32_t y_scale_q16;
  int32_t y_offset_q16;
} Touch_Calibration;

/* Snapshot of the four-point interactive calibration process. */
typedef struct
{
  uint8_t target_index;
  uint8_t target_captured;
  uint8_t complete;
  uint8_t restarted;
  Touch_Point target;
  Touch_Point raw;
} Touch_CalibrationProgress;

typedef enum
{
  TOUCH_GESTURE_NONE = 0,
  TOUCH_GESTURE_DOWN,
  TOUCH_GESTURE_MOVE,
  TOUCH_GESTURE_UP,
  TOUCH_GESTURE_TAP,
  TOUCH_GESTURE_LONG_PRESS,
  TOUCH_GESTURE_DRAG_START,
  TOUCH_GESTURE_DRAG_MOVE,
  TOUCH_GESTURE_DRAG_END,
  TOUCH_GESTURE_SWIPE_LEFT,
  TOUCH_GESTURE_SWIPE_RIGHT,
  TOUCH_GESTURE_SWIPE_UP,
  TOUCH_GESTURE_SWIPE_DOWN,
  TOUCH_GESTURE_MULTI_TOUCH
} Touch_GestureType;

typedef struct
{
  Touch_GestureType type;
  Touch_Point point;
  uint8_t touch_count;
  int16_t delta_x;
  int16_t delta_y;
  uint32_t duration_ms;
} Touch_Gesture;

typedef struct
{
  uint8_t active;
  uint8_t started;
  uint8_t released;
  Touch_Point start;
  Touch_Point current;
  int16_t delta_x;
  int16_t delta_y;
} Touch_DragState;

typedef enum
{
  TOUCH_POWER_ACTIVE = 0,
  TOUCH_POWER_MONITOR = 1,
  TOUCH_POWER_STANDBY = 2,
  TOUCH_POWER_HIBERNATE = 3
} Touch_PowerMode;

/* Initialize after MX_I2C4_Init. The STM32H750B-DK touch controller is FT5336. */
HAL_StatusTypeDef Touch_Init(I2C_HandleTypeDef *i2c);
void Touch_DeInit(void);
HAL_StatusTypeDef Touch_GetChipId(uint8_t *chip_id);
HAL_StatusTypeDef Touch_IsTouched(uint8_t *is_touched);
/* Raw coordinates are controller coordinates before rotation/calibration. */
HAL_StatusTypeDef Touch_GetRawState(Touch_State *state);
/* Screen coordinates after the selected rotation or calibration transform. */
HAL_StatusTypeDef Touch_GetState(Touch_State *state);
HAL_StatusTypeDef Touch_GetPoint(const Touch_State *state, uint8_t index,
                                 Touch_Point *point);
HAL_StatusTypeDef Touch_GetSingle(const Touch_State *state, Touch_Point *point);
HAL_StatusTypeDef Touch_GetTwo(const Touch_State *state, Touch_Point *point1,
                               Touch_Point *point2);
HAL_StatusTypeDef Touch_GetThree(const Touch_State *state, Touch_Point *point1,
                                 Touch_Point *point2, Touch_Point *point3);

void Touch_SetRotation(Touch_Rotation rotation);
void Touch_ResetCalibration(void);
HAL_StatusTypeDef Touch_SetCalibration(const Touch_Calibration *calibration);
HAL_StatusTypeDef Touch_GetCalibration(Touch_Calibration *calibration);
/* Map three non-collinear raw samples to known LCD pixel targets. */
HAL_StatusTypeDef Touch_Calibrate3Point(const Touch_Point raw[3],
                                        const Touch_Point screen[3]);
/* Least-squares affine calibration from four measured targets. */
HAL_StatusTypeDef Touch_Calibrate4Point(const Touch_Point raw[4],
                                        const Touch_Point screen[4]);
/* Start and poll the touch sampling flow; poll every 10-20 ms. */
HAL_StatusTypeDef Touch_CalibrationBegin(
    const Touch_Point screen_targets[TOUCH_CALIBRATION_POINT_COUNT]);
HAL_StatusTypeDef Touch_CalibrationPoll(Touch_CalibrationProgress *progress);
HAL_StatusTypeDef Touch_ApplyCalibration(Touch_Point *point);
HAL_StatusTypeDef Touch_SetThreshold(uint8_t threshold);
HAL_StatusTypeDef Touch_GetThreshold(uint8_t *threshold);
HAL_StatusTypeDef Touch_SetPowerMode(Touch_PowerMode mode);
HAL_StatusTypeDef Touch_GetFirmwareVersion(uint16_t *version);
void Touch_SetGestureThresholds(uint16_t drag_pixels, uint16_t swipe_pixels,
                                uint32_t long_press_ms, uint32_t tap_max_ms);

/* Call regularly (about every 10-20 ms) for tap, swipe, drag, and multi-touch events. */
HAL_StatusTypeDef Touch_Update(Touch_Gesture *gesture);
/* Returns drag start/current points and displacement from the latest Touch_Update. */
HAL_StatusTypeDef Touch_GetDragState(Touch_DragState *drag);

#endif /* TOUCH_H */
