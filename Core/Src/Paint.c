#include "Paint.h"
#include <stdio.h>
#include <string.h>

#define PAINT_TOOLBAR_HEIGHT 34U
#define PAINT_STATUS_HEIGHT  16U
#define PAINT_CANVAS_TOP     (PAINT_TOOLBAR_HEIGHT + PAINT_STATUS_HEIGHT)
#define PAINT_CANVAS_BOTTOM (LCDTFT_HEIGHT - 1U)
#define PAINT_OBJECT_LIMIT   300U
#define PAINT_TOOL_BUTTONS   11U
#define PAINT_HANDLE_RADIUS  9U

typedef struct
{
  Paint_Tool type;
  int16_t x1;
  int16_t y1;
  int16_t x2;
  int16_t y2;
  uint16_t color;
  uint16_t group;
  uint8_t width;
} Paint_Object;

typedef enum
{
  PAINT_DRAG_NONE = 0,
  PAINT_DRAG_MOVE,
  PAINT_DRAG_RESIZE
} Paint_DragMode;

static const char *const paint_button_labels[PAINT_TOOL_BUTTONS] =
{
  "PEN", "LINE", "RECT", "OVAL", "ERASE", "MOVE",
  "UNDO", "SIZE", "COLOR", "CLEAR", "ROT"
};

static const uint16_t paint_palette[] =
{
  LCDTFT_COLOR_BLACK,
  LCDTFT_COLOR_RED,
  LCDTFT_COLOR_GREEN,
  LCDTFT_COLOR_BLUE,
  LCDTFT_COLOR_YELLOW,
  LCDTFT_COLOR_CYAN,
  LCDTFT_COLOR_MAGENTA,
  LCDTFT_RGB565(255U, 128U, 0U),
  LCDTFT_COLOR_GRAY
};

static const uint8_t paint_sizes[] = {1U, 3U, 5U, 7U, 9U, 13U};
static Paint_Object paint_objects[PAINT_OBJECT_LIMIT];
static uint16_t paint_object_count;
static uint16_t paint_next_group;
static uint16_t paint_active_group;
static int16_t paint_selected_object = -1;
static Paint_Tool paint_tool = PAINT_TOOL_BRUSH;
static uint16_t paint_color = LCDTFT_COLOR_BLACK;
static uint8_t paint_color_index;
static uint8_t paint_size_index = 2U;
static uint8_t paint_rotation_180;
static uint8_t paint_touch_active;
static uint8_t paint_toolbar_capture;
static uint8_t paint_preview_active;
static Paint_Object paint_preview;
static Paint_DragMode paint_drag_mode;
static Paint_Object paint_drag_original;
static Touch_Point paint_drag_start;
static Touch_Point paint_last_point;
static Touch_Point paint_resize_anchor;
static UART_HandleTypeDef *paint_log_uart;

static int32_t Paint_ClampX(int32_t x)
{
  if (x < 0)
  {
    return 0;
  }
  if (x >= (int32_t)LCDTFT_WIDTH)
  {
    return (int32_t)LCDTFT_WIDTH - 1;
  }
  return x;
}

static int32_t Paint_ClampY(int32_t y)
{
  if (y < (int32_t)PAINT_CANVAS_TOP)
  {
    return (int32_t)PAINT_CANVAS_TOP;
  }
  if (y > (int32_t)PAINT_CANVAS_BOTTOM)
  {
    return (int32_t)PAINT_CANVAS_BOTTOM;
  }
  return y;
}

static Touch_Point Paint_ScreenToCanvas(Touch_Point point)
{
  point.x = (uint16_t)Paint_ClampX(point.x);
  point.y = (uint16_t)Paint_ClampY(point.y);
  if (paint_rotation_180 != 0U)
  {
    point.x = (uint16_t)(LCDTFT_WIDTH - 1U - point.x);
    point.y = (uint16_t)(PAINT_CANVAS_TOP + PAINT_CANVAS_BOTTOM - point.y);
  }
  return point;
}

static Touch_Point Paint_CanvasToScreen(Touch_Point point)
{
  /* A 180 degree transform is its own inverse. */
  return Paint_ScreenToCanvas(point);
}

static void Paint_GetBounds(const Paint_Object *object,
                            int32_t *left, int32_t *top,
                            int32_t *right, int32_t *bottom)
{
  *left = (object->x1 < object->x2) ? object->x1 : object->x2;
  *right = (object->x1 > object->x2) ? object->x1 : object->x2;
  *top = (object->y1 < object->y2) ? object->y1 : object->y2;
  *bottom = (object->y1 > object->y2) ? object->y1 : object->y2;
}

static void Paint_DrawSelection(void)
{
  int32_t left;
  int32_t top;
  int32_t right;
  int32_t bottom;
  Touch_Point corners[4];
  uint8_t index;

  if ((paint_selected_object < 0) ||
      ((uint16_t)paint_selected_object >= paint_object_count))
  {
    return;
  }

  Paint_GetBounds(&paint_objects[paint_selected_object],
                  &left, &top, &right, &bottom);
  left = Paint_ClampX(left - 4);
  right = Paint_ClampX(right + 4);
  top = Paint_ClampY(top - 4);
  bottom = Paint_ClampY(bottom + 4);
  corners[0].x = (uint16_t)left; corners[0].y = (uint16_t)top;
  corners[1].x = (uint16_t)right; corners[1].y = (uint16_t)top;
  corners[2].x = (uint16_t)right; corners[2].y = (uint16_t)bottom;
  corners[3].x = (uint16_t)left; corners[3].y = (uint16_t)bottom;
  for (index = 0U; index < 4U; index++)
  {
    corners[index] = Paint_CanvasToScreen(corners[index]);
  }

  left = corners[0].x;
  right = corners[0].x;
  top = corners[0].y;
  bottom = corners[0].y;
  for (index = 1U; index < 4U; index++)
  {
    if (corners[index].x < left) left = corners[index].x;
    if (corners[index].x > right) right = corners[index].x;
    if (corners[index].y < top) top = corners[index].y;
    if (corners[index].y > bottom) bottom = corners[index].y;
  }
  (void)LcdTft_DrawRect((uint16_t)left, (uint16_t)top,
                        (uint16_t)(right - left + 1),
                        (uint16_t)(bottom - top + 1), LCDTFT_COLOR_BLUE);

  for (index = 0U; index < 4U; index++)
  {
    uint16_t hx = corners[index].x;
    uint16_t hy = corners[index].y;
    uint16_t x0 = (hx > 3U) ? (uint16_t)(hx - 3U) : 0U;
    uint16_t y0 = (hy > 3U) ? (uint16_t)(hy - 3U) : 0U;
    (void)LcdTft_FillRect(x0, y0, 7U, 7U, LCDTFT_COLOR_BLUE);
    (void)LcdTft_DrawPixel(hx, hy, LCDTFT_COLOR_WHITE);
  }
}

static void Paint_DrawToolbar(void)
{
  uint8_t button;
  (void)LcdTft_FillRect(0U, 0U, LCDTFT_WIDTH, PAINT_TOOLBAR_HEIGHT,
                        LCDTFT_RGB565(20U, 27U, 38U));

  for (button = 0U; button < PAINT_TOOL_BUTTONS; button++)
  {
    uint16_t x0 = (uint16_t)(((uint32_t)button * LCDTFT_WIDTH) /
                             PAINT_TOOL_BUTTONS);
    uint16_t x1 = (uint16_t)(((uint32_t)(button + 1U) * LCDTFT_WIDTH) /
                             PAINT_TOOL_BUTTONS);
    uint16_t button_width = (uint16_t)(x1 - x0);
    uint8_t is_selected = (button < 6U && (uint8_t)paint_tool == button);
    uint16_t fill = is_selected ? LCDTFT_RGB565(14U, 105U, 117U) :
                                  LCDTFT_RGB565(35U, 45U, 58U);
    uint16_t label_length = (uint16_t)strlen(paint_button_labels[button]);
    uint16_t label_x = (uint16_t)(x0 +
        ((button_width > (label_length * 6U)) ?
         (button_width - label_length * 6U) / 2U : 1U));

    (void)LcdTft_FillRect(x0, 2U, button_width - 1U, 29U, fill);
    (void)LcdTft_WriteString(label_x, 13U, paint_button_labels[button],
                             LCDTFT_COLOR_WHITE, fill);
  }

  (void)LcdTft_FillRect(0U, 32U, LCDTFT_WIDTH, 2U,
                        LCDTFT_RGB565(26U, 190U, 170U));
}

static void Paint_DrawStatus(void)
{
  static const char *const tool_names[] =
      {"PEN", "LINE", "RECT", "OVAL", "ERASER", "SELECT"};
  char status[48];

  (void)snprintf(status, sizeof(status), "%s  SIZE %u  CANVAS %s",
                 tool_names[(uint8_t)paint_tool],
                 (unsigned)paint_sizes[paint_size_index],
                 paint_rotation_180 ? "180" : "0");
  (void)LcdTft_FillRect(0U, PAINT_TOOLBAR_HEIGHT, LCDTFT_WIDTH,
                        PAINT_STATUS_HEIGHT, LCDTFT_RGB565(44U, 55U, 67U));
  (void)LcdTft_WriteString(6U, 38U, status, LCDTFT_COLOR_WHITE,
                           LCDTFT_RGB565(44U, 55U, 67U));
  (void)LcdTft_FillRect(448U, 38U, 24U, 10U, paint_color);
  (void)LcdTft_DrawRect(447U, 37U, 26U, 12U, LCDTFT_COLOR_WHITE);
}

static void Paint_DrawObject(const Paint_Object *object)
{
  Touch_Point first = {0};
  Touch_Point second = {0};

  first.x = (uint16_t)object->x1;
  first.y = (uint16_t)object->y1;
  second.x = (uint16_t)object->x2;
  second.y = (uint16_t)object->y2;
  first = Paint_CanvasToScreen(first);
  second = Paint_CanvasToScreen(second);

  switch (object->type)
  {
    case PAINT_TOOL_BRUSH:
      (void)LcdTft_DrawThickLine(first.x, first.y, second.x, second.y,
                                 object->color, object->width);
      break;
    case PAINT_TOOL_ERASER:
      (void)LcdTft_DrawThickLine(first.x, first.y, second.x, second.y,
                                 LCDTFT_COLOR_WHITE, object->width);
      break;
    case PAINT_TOOL_LINE:
      (void)LcdTft_DrawThickLine(first.x, first.y, second.x, second.y,
                                 object->color, object->width);
      break;
    case PAINT_TOOL_RECTANGLE:
    {
      uint16_t left = (first.x < second.x) ? first.x : second.x;
      uint16_t right = (first.x > second.x) ? first.x : second.x;
      uint16_t top = (first.y < second.y) ? first.y : second.y;
      uint16_t bottom = (first.y > second.y) ? first.y : second.y;
      (void)LcdTft_DrawThickLine(left, top, right, top,
                                 object->color, object->width);
      (void)LcdTft_DrawThickLine(right, top, right, bottom,
                                 object->color, object->width);
      (void)LcdTft_DrawThickLine(right, bottom, left, bottom,
                                 object->color, object->width);
      (void)LcdTft_DrawThickLine(left, bottom, left, top,
                                 object->color, object->width);
      break;
    }
    case PAINT_TOOL_ELLIPSE:
      (void)LcdTft_DrawEllipse(first.x, first.y, second.x, second.y,
                               object->color, object->width);
      break;
    default:
      break;
  }
}

static void Paint_RenderAll(void)
{
  uint16_t index;

  LcdTft_BeginBatch();
  (void)LcdTft_FillRect(0U, PAINT_CANVAS_TOP, LCDTFT_WIDTH,
                        (uint16_t)(LCDTFT_HEIGHT - PAINT_CANVAS_TOP),
                        LCDTFT_COLOR_WHITE);
  for (index = 0U; index < paint_object_count; index++)
  {
    Paint_DrawObject(&paint_objects[index]);
  }
  if (paint_preview_active != 0U)
  {
    Paint_DrawObject(&paint_preview);
  }
  Paint_DrawSelection();
  Paint_DrawToolbar();
  Paint_DrawStatus();
  LcdTft_EndBatch();
}

static void Paint_AddObject(Paint_Tool type, Touch_Point first,
                            Touch_Point second, uint16_t color, uint8_t width)
{
  Paint_Object *object;

  if (paint_object_count >= PAINT_OBJECT_LIMIT)
  {
    return;
  }
  object = &paint_objects[paint_object_count++];
  object->type = type;
  object->x1 = (int16_t)first.x;
  object->y1 = (int16_t)first.y;
  object->x2 = (int16_t)second.x;
  object->y2 = (int16_t)second.y;
  object->color = color;
  object->group = paint_active_group;
  object->width = width;
}

static void Paint_RemoveLastGroup(void)
{
  uint16_t group;
  if (paint_object_count == 0U)
  {
    return;
  }
  group = paint_objects[paint_object_count - 1U].group;
  do
  {
    paint_object_count--;
  } while ((paint_object_count > 0U) &&
           (paint_objects[paint_object_count - 1U].group == group));
  paint_selected_object = -1;
}

static int16_t Paint_FindObject(Touch_Point point)
{
  int32_t index;

  for (index = (int32_t)paint_object_count - 1; index >= 0; index--)
  {
    int32_t left;
    int32_t right;
    int32_t top;
    int32_t bottom;
    Paint_GetBounds(&paint_objects[index], &left, &top, &right, &bottom);
    if (((int32_t)point.x >= left - PAINT_HANDLE_RADIUS) &&
        ((int32_t)point.x <= right + PAINT_HANDLE_RADIUS) &&
        ((int32_t)point.y >= top - PAINT_HANDLE_RADIUS) &&
        ((int32_t)point.y <= bottom + PAINT_HANDLE_RADIUS))
    {
      return (int16_t)index;
    }
  }
  return -1;
}

static int8_t Paint_FindResizeHandle(const Paint_Object *object,
                                     Touch_Point point)
{
  int32_t left;
  int32_t right;
  int32_t top;
  int32_t bottom;
  int32_t hx[4];
  int32_t hy[4];
  uint8_t index;

  Paint_GetBounds(object, &left, &top, &right, &bottom);
  hx[0] = left;  hy[0] = top;
  hx[1] = right; hy[1] = top;
  hx[2] = right; hy[2] = bottom;
  hx[3] = left;  hy[3] = bottom;
  for (index = 0U; index < 4U; index++)
  {
    int32_t dx = (int32_t)point.x - hx[index];
    int32_t dy = (int32_t)point.y - hy[index];
    if ((dx * dx + dy * dy) <= (PAINT_HANDLE_RADIUS * PAINT_HANDLE_RADIUS))
    {
      return (int8_t)index;
    }
  }
  return -1;
}

static void Paint_StartSelectionDrag(Touch_Point point)
{
  int16_t candidate = Paint_FindObject(point);
  int8_t handle;
  int32_t left;
  int32_t top;
  int32_t right;
  int32_t bottom;

  paint_selected_object = candidate;
  paint_drag_mode = PAINT_DRAG_NONE;
  if (candidate < 0)
  {
    Paint_RenderAll();
    return;
  }

  paint_drag_original = paint_objects[candidate];
  paint_drag_start = point;
  Paint_GetBounds(&paint_drag_original, &left, &top, &right, &bottom);
  handle = Paint_FindResizeHandle(&paint_drag_original, point);
  if (handle >= 0)
  {
    paint_drag_mode = PAINT_DRAG_RESIZE;
    switch (handle)
    {
      case 0: paint_resize_anchor.x = (uint16_t)right;
              paint_resize_anchor.y = (uint16_t)bottom; break;
      case 1: paint_resize_anchor.x = (uint16_t)left;
              paint_resize_anchor.y = (uint16_t)bottom; break;
      case 2: paint_resize_anchor.x = (uint16_t)left;
              paint_resize_anchor.y = (uint16_t)top; break;
      default: paint_resize_anchor.x = (uint16_t)right;
               paint_resize_anchor.y = (uint16_t)top; break;
    }
  }
  else
  {
    paint_drag_mode = PAINT_DRAG_MOVE;
  }
  Paint_RenderAll();
}

static void Paint_UpdateSelectionDrag(Touch_Point point)
{
  Paint_Object *object;
  int32_t dx;
  int32_t dy;

  if ((paint_drag_mode == PAINT_DRAG_NONE) || (paint_selected_object < 0))
  {
    return;
  }
  object = &paint_objects[paint_selected_object];
  if (paint_drag_mode == PAINT_DRAG_MOVE)
  {
    int32_t left;
    int32_t top;
    int32_t right;
    int32_t bottom;
    Paint_GetBounds(&paint_drag_original, &left, &top, &right, &bottom);
    dx = (int32_t)point.x - paint_drag_start.x;
    dy = (int32_t)point.y - paint_drag_start.y;
    if (left + dx < 0) dx = -left;
    if (right + dx >= (int32_t)LCDTFT_WIDTH)
      dx = (int32_t)LCDTFT_WIDTH - 1 - right;
    if (top + dy < (int32_t)PAINT_CANVAS_TOP)
      dy = (int32_t)PAINT_CANVAS_TOP - top;
    if (bottom + dy > (int32_t)PAINT_CANVAS_BOTTOM)
      dy = (int32_t)PAINT_CANVAS_BOTTOM - bottom;
    object->x1 = (int16_t)(paint_drag_original.x1 + dx);
    object->y1 = (int16_t)(paint_drag_original.y1 + dy);
    object->x2 = (int16_t)(paint_drag_original.x2 + dx);
    object->y2 = (int16_t)(paint_drag_original.y2 + dy);
  }
  else
  {
    object->x1 = (int16_t)paint_resize_anchor.x;
    object->y1 = (int16_t)paint_resize_anchor.y;
    object->x2 = (int16_t)point.x;
    object->y2 = (int16_t)point.y;
  }
  Paint_RenderAll();
}

static void Paint_CycleSize(void)
{
  paint_size_index++;
  if (paint_size_index >= (sizeof(paint_sizes) / sizeof(paint_sizes[0])))
  {
    paint_size_index = 0U;
  }
}

static void Paint_CycleColor(void)
{
  paint_color_index++;
  if (paint_color_index >= (sizeof(paint_palette) / sizeof(paint_palette[0])))
  {
    paint_color_index = 0U;
  }
  paint_color = paint_palette[paint_color_index];
}

static void Paint_HandleToolbar(uint16_t x)
{
  uint8_t button = (uint8_t)(((uint32_t)x * PAINT_TOOL_BUTTONS) /
                             LCDTFT_WIDTH);
  if (button >= PAINT_TOOL_BUTTONS)
  {
    button = (uint8_t)(PAINT_TOOL_BUTTONS - 1U);
  }
  if (button < 6U)
  {
    paint_tool = (Paint_Tool)button;
    paint_selected_object = -1;
  }
  else
  {
    switch (button)
    {
      case 6U:
        Paint_RemoveLastGroup();
        break;
      case 7U:
        Paint_CycleSize();
        break;
      case 8U:
        Paint_CycleColor();
        break;
      case 9U:
        paint_object_count = 0U;
        paint_selected_object = -1;
        break;
      case 10U:
        paint_rotation_180 ^= 1U;
        break;
      default:
        break;
    }
  }
  Paint_RenderAll();
}

static void Paint_LogTouch(const Touch_Point *point)
{
  if (paint_log_uart != NULL)
  {
    char message[48];
    (void)snprintf(message, sizeof(message), "Paint X=%u Y=%u\r\n",
                   (unsigned)point->x, (unsigned)point->y);
    (void)HAL_UART_Transmit(paint_log_uart, (uint8_t *)message,
                            (uint16_t)strlen(message), 50U);
  }
}

HAL_StatusTypeDef Paint_Init(UART_HandleTypeDef *log_uart)
{
  paint_log_uart = log_uart;
  paint_object_count = 0U;
  paint_next_group = 0U;
  paint_active_group = 0U;
  paint_selected_object = -1;
  paint_tool = PAINT_TOOL_BRUSH;
  paint_color_index = 0U;
  paint_color = paint_palette[paint_color_index];
  paint_size_index = 2U;
  paint_rotation_180 = 0U;
  paint_touch_active = 0U;
  paint_toolbar_capture = 0U;
  paint_preview_active = 0U;
  paint_drag_mode = PAINT_DRAG_NONE;
  LcdTft_Clear(LCDTFT_COLOR_WHITE);
  Paint_RenderAll();
  return HAL_OK;
}

void Paint_ClearCanvas(void)
{
  paint_object_count = 0U;
  paint_active_group = 0U;
  paint_selected_object = -1;
  paint_preview_active = 0U;
  Paint_RenderAll();
}

void Paint_Undo(void)
{
  Paint_RemoveLastGroup();
  Paint_RenderAll();
}

void Paint_SetTool(Paint_Tool tool)
{
  if (tool <= PAINT_TOOL_SELECT)
  {
    paint_tool = tool;
    paint_selected_object = -1;
    Paint_RenderAll();
  }
}

void Paint_SetColor(uint16_t rgb565)
{
  paint_color = rgb565;
  Paint_RenderAll();
}

void Paint_SetBrushSize(uint8_t pixels)
{
  uint8_t index;
  for (index = 0U; index < (sizeof(paint_sizes) / sizeof(paint_sizes[0])); index++)
  {
    if (pixels <= paint_sizes[index])
    {
      paint_size_index = index;
      Paint_RenderAll();
      return;
    }
  }
  paint_size_index = (uint8_t)((sizeof(paint_sizes) / sizeof(paint_sizes[0])) - 1U);
  Paint_RenderAll();
}

void Paint_RotateCanvas180(void)
{
  paint_rotation_180 ^= 1U;
  Paint_RenderAll();
}

uint8_t Paint_GetRotation180(void)
{
  return paint_rotation_180;
}

void Paint_Update(void)
{
  Touch_State touch;
  Touch_Point screen_point;
  Touch_Point point;

  if (Touch_GetState(&touch) != HAL_OK)
  {
    return;
  }
  if (touch.count == 0U)
  {
    if (paint_touch_active != 0U)
    {
      if ((paint_toolbar_capture == 0U) &&
          (paint_tool != PAINT_TOOL_SELECT) &&
          (paint_tool != PAINT_TOOL_BRUSH) &&
          (paint_tool != PAINT_TOOL_ERASER) &&
          (paint_preview_active != 0U))
      {
        Paint_AddObject(paint_preview.type,
                        (Touch_Point){(uint16_t)paint_preview.x1,
                                      (uint16_t)paint_preview.y1, 0U, 0U, 0U, 0U},
                        (Touch_Point){(uint16_t)paint_preview.x2,
                                      (uint16_t)paint_preview.y2, 0U, 0U, 0U, 0U},
                        paint_preview.color, paint_preview.width);
      }
      paint_active_group = 0U;
      paint_touch_active = 0U;
      paint_toolbar_capture = 0U;
      paint_preview_active = 0U;
      paint_drag_mode = PAINT_DRAG_NONE;
      Paint_RenderAll();
    }
    return;
  }

  screen_point = touch.points[0];
  if (paint_touch_active == 0U)
  {
    paint_touch_active = 1U;
    if (screen_point.y < PAINT_TOOLBAR_HEIGHT)
    {
      paint_toolbar_capture = 1U;
      Paint_HandleToolbar(screen_point.x);
      return;
    }
    if (screen_point.y < PAINT_CANVAS_TOP)
    {
      paint_toolbar_capture = 1U;
      return;
    }

    point = Paint_ScreenToCanvas(screen_point);
    paint_toolbar_capture = 0U;
    paint_drag_start = point;
    paint_last_point = point;
    paint_next_group++;
    if (paint_next_group == 0U)
    {
      paint_next_group = 1U;
    }
    paint_active_group = paint_next_group;
    if (paint_tool == PAINT_TOOL_SELECT)
    {
      Paint_StartSelectionDrag(point);
    }
    else if ((paint_tool == PAINT_TOOL_BRUSH) ||
             (paint_tool == PAINT_TOOL_ERASER))
    {
      paint_selected_object = -1;
      Paint_AddObject(paint_tool, point, point,
                      (paint_tool == PAINT_TOOL_ERASER) ?
                      LCDTFT_COLOR_WHITE : paint_color,
                      paint_sizes[paint_size_index]);
      Paint_RenderAll();
      Paint_LogTouch(&screen_point);
    }
    else
    {
      paint_preview.type = paint_tool;
      paint_preview.x1 = (int16_t)point.x;
      paint_preview.y1 = (int16_t)point.y;
      paint_preview.x2 = (int16_t)point.x;
      paint_preview.y2 = (int16_t)point.y;
      paint_preview.color = paint_color;
      paint_preview.width = paint_sizes[paint_size_index];
      paint_preview_active = 1U;
      Paint_RenderAll();
      Paint_LogTouch(&screen_point);
    }
    return;
  }

  if (paint_toolbar_capture != 0U)
  {
    return;
  }
  point = Paint_ScreenToCanvas(screen_point);
  if (point.x == paint_last_point.x && point.y == paint_last_point.y)
  {
    return;
  }

  if (paint_tool == PAINT_TOOL_SELECT)
  {
    Paint_UpdateSelectionDrag(point);
  }
  else if ((paint_tool == PAINT_TOOL_BRUSH) ||
           (paint_tool == PAINT_TOOL_ERASER))
  {
    Paint_AddObject(paint_tool, paint_last_point, point,
                    (paint_tool == PAINT_TOOL_ERASER) ?
                    LCDTFT_COLOR_WHITE : paint_color,
                    paint_sizes[paint_size_index]);
    if (paint_object_count > 0U)
    {
      LcdTft_BeginBatch();
      Paint_DrawObject(&paint_objects[paint_object_count - 1U]);
      LcdTft_EndBatch();
    }
    Paint_LogTouch(&screen_point);
  }
  else
  {
    paint_preview.x2 = (int16_t)point.x;
    paint_preview.y2 = (int16_t)point.y;
    paint_preview_active = 1U;
    Paint_RenderAll();
  }
  paint_last_point = point;
}
