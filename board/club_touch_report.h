#pragma once
#include <stdbool.h>
#include <stdint.h>

enum { CLUB_REPORT_BYTES=31, CLUB_TOUCH_LIMIT=5 };
bool club_touch_probe(void);
bool club_read_touch_report(uint8_t report[CLUB_REPORT_BYTES]);
