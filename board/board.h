#pragma once
#include <stdbool.h>
#include <stdint.h>
bool board_init(void);
extern uint32_t __framebuffer;
extern volatile uint32_t board_stage;
