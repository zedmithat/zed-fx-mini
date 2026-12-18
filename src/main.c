#include "board.h"
#ifdef CDJ_LINK_MONITOR
#include "cdj_ethernet.h"
#endif
#ifdef SIGNATURE_BOARD_PROFILE
#include "signature_profile.h"
#endif
#include "audio_stream.h"
#include "input_meter.h"
#include "stm32746g_discovery.h"
#ifdef XONE_DJ_FILTER
#include "filter_panel.h"
#endif

static inline void idle(void)
{
#ifdef VECT_TAB_SRAM
    /* Keep the debug access port continuously available for HOTPLUG sampling. */
    __NOP();
#else
    __WFI();
#endif
}

int main(void)
{
    if (!board_init()) {
        BSP_LED_On(LED1);
        for (;;) idle();
    }
#ifdef CDJ_LINK_MONITOR
    cdj_ethernet_init();
#endif
    input_meter_init();
#ifdef XONE_DJ_FILTER
    if (!filter_panel_init()) {
        BSP_LED_On(LED1);
        for (;;) idle();
    }
    uint32_t last_touch = HAL_GetTick();
#ifdef XONE_CLUB_UI
    uint32_t last_panel_draw=last_touch;
#endif
#endif
    if (audio_stream_start()) {
        uint32_t last_draw = HAL_GetTick();
        while (stream_fault == STREAM_OK) {
            uint32_t now = HAL_GetTick();
#ifdef CDJ_LINK_MONITOR
            cdj_ethernet_poll(now);
#ifdef CDJ_LINK_SYNC
            club_panel_link_poll();
#endif
#endif
#ifdef SIGNATURE_BOARD_PROFILE
            signature_profile_poll(processed_blocks);
#endif
#ifdef XONE_DJ_FILTER
#ifdef XONE_CLUB_UI
            if (now-last_touch >= 5) {
                last_touch=now;
                club_panel_poll_touch();
            }
            if (now-last_panel_draw >= 33) {
                last_panel_draw=now;
                filter_panel_poll();
            }
#else
            if (now-last_touch >= 10) {
                last_touch = now;
                filter_panel_poll();
            }
#endif
#endif
            if (now - last_draw >= 40) {
                InputWindow window = audio_take_window();
                if (!window.frames) {
                    stream_fault = STREAM_STALLED;
                    break;
                }
                input_meter_draw(&window, now);
                last_draw = now;
            }
            idle();
        }
    }
    audio_stream_stop();
    input_meter_fault(stream_fault);
    BSP_LED_On(LED1);
    for (;;) idle();
}
