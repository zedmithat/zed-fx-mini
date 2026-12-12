#pragma once
#include <stdint.h>
enum { TS_OK = 0 };
#define TS_MULTI_TOUCH_SUPPORTED 1
enum { TOUCH_EVENT_LIFT_UP=1 };
typedef struct { int touchDetected, touchX[5], touchY[5], touchEventId[5]; } TS_StateTypeDef;
int BSP_TS_Init(int w,int h);
int BSP_TS_GetState(TS_StateTypeDef *state);
uint32_t HAL_GetTick(void);
