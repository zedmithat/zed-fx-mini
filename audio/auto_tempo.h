#pragma once
#include "audio_block.h"
#include <stdbool.h>

void auto_tempo_init(void);
/* Foreground only. Discard pre-tap evidence without touching the IRQ filter. */
void auto_tempo_reset_tracking(void);
/* One producer (audio IRQ), one consumer (foreground). */
void auto_tempo_input(const int16_t *input);
/* Returns the currently supported tempo in hundredths of BPM, or zero. */
unsigned auto_tempo_poll(void);
