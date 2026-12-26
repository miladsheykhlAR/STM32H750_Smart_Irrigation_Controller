#ifndef MENU_H
#define MENU_H

#include "main.h"

typedef enum
{
  MENU_ACTION_NONE = 0,
  MENU_ACTION_OPEN_PAINT
} Menu_Action;

/* Touch-driven home screen. Flash image action expects raw full-screen RGB565
 * pixels at QSPI offset zero. A tap exits demo/image pages back to this menu. */
void Menu_Init(void);
Menu_Action Menu_Update(void);

#endif /* MENU_H */
