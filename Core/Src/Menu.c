#include "Menu.h"
#include "LcdTft.h"
#include "QspiAssets.h"
#include "Touch.h"

#define MENU_ITEM_COUNT 4U
#define MENU_FIRST_ROW_Y 68U
#define MENU_ROW_HEIGHT 46U

static uint8_t menu_touch_down;
static uint8_t menu_subpage_visible;

static void Menu_ShowAssetDiagnostic(const char *message,
                                     const uint8_t *header)
{
  char line[48];
  static const char hex[] = "0123456789ABCDEF";
  uint8_t i;

  LcdTft_Clear(LCDTFT_RGB565(8U, 17U, 31U));
  (void)LcdTft_WriteStringScaled(20U, 48U, "QSPI IMAGE CHECK", 2U,
                                 LCDTFT_COLOR_WHITE,
                                 LCDTFT_RGB565(8U, 17U, 31U));
  (void)LcdTft_WriteString(20U, 92U, message, LCDTFT_COLOR_YELLOW,
                           LCDTFT_RGB565(8U, 17U, 31U));
  if (header != NULL)
  {
    line[0] = 'D'; line[1] = 'A'; line[2] = 'T'; line[3] = 'A';
    line[4] = ' ';
    for (i = 0U; i < 8U; i++)
    {
      line[5U + (i * 3U)] = hex[header[i] >> 4];
      line[6U + (i * 3U)] = hex[header[i] & 0x0FU];
      line[7U + (i * 3U)] = ' ';
    }
    line[29] = '\0';
    (void)LcdTft_WriteString(20U, 122U, line, LCDTFT_COLOR_CYAN,
                             LCDTFT_RGB565(8U, 17U, 31U));
  }
  (void)LcdTft_WriteString(20U, 170U, "NEEDS 480X272 RAW RGB565",
                           LCDTFT_COLOR_WHITE,
                           LCDTFT_RGB565(8U, 17U, 31U));
  (void)LcdTft_WriteString(20U, 194U, "TAP TO RETURN TO MENU",
                           LCDTFT_COLOR_CYAN,
                           LCDTFT_RGB565(8U, 17U, 31U));
}

static void Menu_DrawHome(void)
{
  static const char *const labels[MENU_ITEM_COUNT] =
      {"PAINTING", "LCD GRAPHICS DEMO", "LCD RGB565 DEBUG PATTERN",
       "SHOW QSPI RGB565 IMAGE"};
  uint8_t item;
  const uint16_t background = LCDTFT_RGB565(8U, 17U, 31U);
  const uint16_t card = LCDTFT_RGB565(24U, 39U, 56U);
  const uint16_t edge = LCDTFT_RGB565(48U, 74U, 91U);
  const uint16_t accent = LCDTFT_RGB565(28U, 196U, 171U);

  LcdTft_Clear(background);
  (void)LcdTft_FillRect(0U, 0U, LCDTFT_WIDTH, 56U,
                        LCDTFT_RGB565(13U, 30U, 47U));
  (void)LcdTft_WriteStringScaled(16U, 14U, "SMART IRRIGATION", 2U,
                                 LCDTFT_COLOR_WHITE,
                                 LCDTFT_RGB565(13U, 30U, 47U));
  (void)LcdTft_WriteString(16U, 62U, "SELECT A DEMO", accent, background);

  for (item = 0U; item < MENU_ITEM_COUNT; item++)
  {
    uint16_t y = (uint16_t)(MENU_FIRST_ROW_Y +
                            ((uint16_t)item * MENU_ROW_HEIGHT));
    (void)LcdTft_FillRect(20U, y, 440U, 38U, card);
    (void)LcdTft_DrawRect(20U, y, 440U, 38U, edge);
    (void)LcdTft_FillRect(20U, y, 5U, 38U, accent);
    (void)LcdTft_WriteStringScaled(40U, (uint16_t)(y + 15U), labels[item],
                                   (item == 0U) ? 2U : 1U,
                                   LCDTFT_COLOR_WHITE, card);
  }
  (void)LcdTft_WriteString(20U, 258U, "TAP AN OPTION", LCDTFT_COLOR_GRAY,
                           background);
}

void Menu_Init(void)
{
  menu_touch_down = 0U;
  menu_subpage_visible = 0U;
  Menu_DrawHome();
}

Menu_Action Menu_Update(void)
{
  Touch_State touch;

  if (Touch_GetState(&touch) != HAL_OK)
  {
    return MENU_ACTION_NONE;
  }
  if (touch.count == 0U)
  {
    menu_touch_down = 0U;
    return MENU_ACTION_NONE;
  }
  if (menu_touch_down != 0U)
  {
    return MENU_ACTION_NONE;
  }
  menu_touch_down = 1U;

  if (menu_subpage_visible != 0U)
  {
    menu_subpage_visible = 0U;
    Menu_DrawHome();
    return MENU_ACTION_NONE;
  }

  if ((touch.points[0].y < MENU_FIRST_ROW_Y) ||
      (touch.points[0].y >=
       (MENU_FIRST_ROW_Y + (MENU_ITEM_COUNT * MENU_ROW_HEIGHT))))
  {
    return MENU_ACTION_NONE;
  }

  {
    uint8_t item = (uint8_t)((touch.points[0].y - MENU_FIRST_ROW_Y) /
                             MENU_ROW_HEIGHT);
    if (item == 0U)
    {
      return MENU_ACTION_OPEN_PAINT;
    }
    if (item == 1U)
    {
      menu_subpage_visible = 1U;
      LcdTft_ShowDemo();
      return MENU_ACTION_NONE;
    }
    if (item == 2U)
    {
      menu_subpage_visible = 1U;
      LcdTft_ShowDebugPattern();
      return MENU_ACTION_NONE;
    }
  }

  {
    uint8_t header[16];
    if (QspiAssets_Read(0U, header, sizeof(header), 1000U) != HAL_OK)
    {
      Menu_ShowAssetDiagnostic("QSPI READ FAILED", NULL);
      menu_subpage_visible = 1U;
      return MENU_ACTION_NONE;
    }

    if ((header[0] == 0xFFU && header[1] == 0xFFU &&
         header[2] == 0xFFU && header[3] == 0xFFU) ||
        (header[0] == 0x00U && header[1] == 0x00U &&
         header[2] == 0x00U && header[3] == 0x00U))
    {
      Menu_ShowAssetDiagnostic("FLASH EMPTY OR ERASED", header);
      menu_subpage_visible = 1U;
      return MENU_ACTION_NONE;
    }

    if ((header[0] == 0xFFU && header[1] == 0xD8U && header[2] == 0xFFU) ||
        (header[0] == 0x89U && header[1] == 0x50U &&
         header[2] == 0x4EU && header[3] == 0x47U) ||
        (header[0] == 'B' && header[1] == 'M'))
    {
      Menu_ShowAssetDiagnostic("CONVERT FILE TO RGB565", header);
      menu_subpage_visible = 1U;
      return MENU_ACTION_NONE;
    }

  if (QspiAssets_LoadRgb565(0U, LcdTft_GetFramebuffer(),
                            LCDTFT_WIDTH, LCDTFT_HEIGHT,
                            LCDTFT_WIDTH) == HAL_OK)
  {
    LcdTft_Flush();
  }
  else
  {
      Menu_ShowAssetDiagnostic("RGB565 LOAD FAILED", header);
    }
  }
  menu_subpage_visible = 1U;
  return MENU_ACTION_NONE;
}
