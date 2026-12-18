#pragma once
#include <stdbool.h>
bool filter_panel_init(void);
void filter_panel_poll(void);
#ifdef XONE_CLUB_UI
void club_panel_poll_touch(void);
#ifdef CDJ_LINK_SYNC
void club_panel_link_poll(void);
#endif
#endif
#ifdef XONE_SIGNATURE
#include <stdint.h>
void filter_panel_midi_byte(uint8_t byte,uint32_t time_us);
#endif
