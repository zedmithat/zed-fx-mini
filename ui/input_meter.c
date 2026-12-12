#include "input_meter.h"
#include "stm32746g_discovery_lcd.h"
#include "arm_math.h"
#include <math.h>
#include <stdbool.h>

#ifdef XONE_PERFORMANCE
enum { BAR_X = 275, BAR_WIDTH = 131, CHANNEL_X = 254 };
#else
enum { BAR_X = 54, BAR_WIDTH = 348, CHANNEL_X = 12 };
#endif
static const uint32_t bg = 0xFF0D1117, text = 0xFFE3E8ED, rail = 0xFF28323A;
static const uint32_t rms_color = 0xFF44CBA1, peak_color = 0xFFFFCF63, red = 0xFFFF515D;
static uint32_t last_clip[CHANNELS];
static bool clip_seen[CHANNELS];

static void label(unsigned x, unsigned y, const char *value, uint32_t color)
{
    BSP_LCD_SetBackColor(bg);
    BSP_LCD_SetTextColor(color);
    BSP_LCD_DisplayStringAt(x, y, (uint8_t *)value, LEFT_MODE);
}

static void rect(unsigned x, unsigned y, unsigned width, unsigned height, uint32_t color)
{
    if (!width) return;
    BSP_LCD_SetTextColor(color);
    BSP_LCD_FillRect(x, y, width, height);
}

void input_meter_init(void)
{
    BSP_LCD_Clear(bg);
#ifdef XONE_DJ_FILTER
    BSP_LCD_SetFont(&Font16);
    label(CHANNEL_X,46,"L",text);
    label(CHANNEL_X,73,"R",text);
#else
    BSP_LCD_SetFont(&Font20);
#ifdef XONE_DUB_DELAY
    label(18, 18, "DUB TAPE DELAY", text);
#else
    label(18, 18, "LINE INPUT", text);
#endif
    BSP_LCD_SetFont(&Font16);
#ifdef PHASE1_LATENCY_TEST
    label(18, 48, "LATENCY TEST  /  CN10 -> CN11", text);
#elif defined(XONE_DUB_DELAY)
    label(18, 48, "120 BPM  /  1/4  /  KILL-DRY", text);
#else
    label(18, 48, "48 kHz  /  STEREO  /  PASS-THROUGH", text);
#endif
    label(20, 106, "L", text);
    label(20, 164, "R", text);
    label(54, 202, "-60", text);
    label(218, 202, "-30", text);
    label(356, 202, "0 dBFS", text);
    label(54, 240, "RMS", rms_color);
    label(126, 240, "PEAK", peak_color);
#ifdef XONE_DUB_DELAY
    label(228, 240, "INPUT   /   FB 0%", text);
#endif
#endif
}

static unsigned meter_width(float level)
{
    if (level <= 32.768f) return 0;
    float db = 20.0f * log10f(level / 32768.0f);
    if (db >= 0) return BAR_WIDTH;
    return (unsigned)((db + 60.0f) * (BAR_WIDTH / 60.0f));
}

void input_meter_draw(const InputWindow *window, uint32_t now)
{
    for (unsigned ch = 0; ch < CHANNELS; ++ch) {
        float rms = 0;
        if (window->frames) arm_sqrt_f32((float)window->energy[ch] / window->frames, &rms);
#ifdef XONE_DJ_FILTER
        unsigned y = 42 + 27 * ch;
#else
        unsigned y = 102 + 58 * ch;
#endif
        unsigned peak = meter_width((float)window->peak[ch]);
        rect(BAR_X, y, BAR_WIDTH, 24, rail);
        rect(BAR_X, y, meter_width(rms), 24, rms_color);
        if (peak) rect(BAR_X + peak - 1, y, 2, 24, peak_color);
        if (window->peak[ch] >= CLIP_WARNING) {
            last_clip[ch] = now;
            clip_seen[ch] = true;
        }
        if (now - last_clip[ch] >= 750) clip_seen[ch] = false;
        label(420, y + 4, "CLIP", clip_seen[ch] ? red : rail);
    }
}

void input_meter_fault(unsigned code)
{
    char message[] = "AUDIO STOPPED  0";
    message[sizeof message - 2] = (char)('0' + code);
    BSP_LCD_Clear(bg);
    label(24, 112, message, red);
}
