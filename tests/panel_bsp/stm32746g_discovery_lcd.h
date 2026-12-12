#pragma once
#include <stdint.h>
enum { LEFT_MODE = 0 };
#ifdef XONE_CLUB_UI
void BSP_LCD_Clear(uint32_t color);
#else
extern int Font16;
void BSP_LCD_SetFont(int *font);
#endif
void BSP_LCD_SetTextColor(uint32_t color);
void BSP_LCD_SetBackColor(uint32_t color);
void BSP_LCD_FillRect(int x,int y,int w,int h);
void BSP_LCD_DisplayStringAt(int x,int y,uint8_t *text,int alignment);
