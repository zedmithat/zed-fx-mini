#pragma once
#include <stdint.h>
void latency_probe(const int16_t *input, int16_t *output);
#ifdef TEST_ANALOG_LOOP
void analog_probe_block(const int16_t *input, int16_t *output);
#endif
