#pragma once
#include <stdbool.h>

/* Foreground only. Full brightness or 25% PWM duty on LCD_BL_CTRL. */
void backlight_dim(bool dim);
