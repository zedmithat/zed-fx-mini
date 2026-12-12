#include "line_codec.h"
#include "stm32746g_discovery.h"
#include "wm8994.h"

bool line_codec_start(void)
{
    const uint8_t addr = AUDIO_I2C_ADDRESS;
    if (wm8994_ReadID(addr) != WM8994_ID || wm8994_Reset(addr) != 0)
        return false;
    if (wm8994_Init(addr, INPUT_DEVICE_INPUT_LINE_1 | OUTPUT_DEVICE_HEADPHONE,
                    0, AUDIO_FREQUENCY_48K) != 0)
        return false;

    /* Line PGA to input mixer at unity; silence the other mixer paths.
       BSP defaults include +30 dB mixer boost and enable ADC compression. */
    AUDIO_IO_Write(addr, 0x29, 0x0020);
    AUDIO_IO_Write(addr, 0x2A, 0x0020);
    AUDIO_IO_Write(addr, 0x440, 0);
    AUDIO_IO_Write(addr, 0x18, 0x000B);  /* IN1L at unity */
    AUDIO_IO_Write(addr, 0x1A, 0x010B);  /* latch both PGAs */
    AUDIO_IO_Write(addr, 0x400, 0x00C0); /* AIF1 ADC1 digital unity */
    AUDIO_IO_Write(addr, 0x401, 0x01C0);
    AUDIO_IO_Write(addr, 0x410, 0x1800); /* stereo ADC hi-fi DC removal */
    AUDIO_IO_Write(addr, 0x36, 0);
    AUDIO_IO_Write(addr, 0x01, 0x0303);  /* HPOUT1 only, speaker drivers off */
    AUDIO_IO_Write(addr, 0x03, 0);
    AUDIO_IO_Write(addr, 0x2D, 0x0100);  /* direct DAC1 to HPOUT1 */
    AUDIO_IO_Write(addr, 0x2E, 0x0100);
    AUDIO_IO_Write(addr, 0x1C, 0x0077);  /* HPOUT1 -2 dB */
    AUDIO_IO_Write(addr, 0x1D, 0x0177);
    bool ready = AUDIO_IO_Read(addr, 0x29) == 0x20 && AUDIO_IO_Read(addr, 0x2A) == 0x20 &&
           (AUDIO_IO_Read(addr, 0x18) & 0x9F) == 11 &&
           (AUDIO_IO_Read(addr, 0x1A) & 0x9F) == 11 &&
           (AUDIO_IO_Read(addr, 0x400) & 0xFF) == 0xC0 &&
           (AUDIO_IO_Read(addr, 0x401) & 0xFF) == 0xC0 &&
           AUDIO_IO_Read(addr, 0x440) == 0 && AUDIO_IO_Read(addr, 0x410) == 0x1800 &&
           AUDIO_IO_Read(addr, 0x2D) == 0x100 && AUDIO_IO_Read(addr, 0x2E) == 0x100 &&
           (AUDIO_IO_Read(addr, 0x1D) & 0x7F) == 0x77 &&
           AUDIO_IO_Read(addr, 0x210) == 0x83;
    if (!ready) return false;
    AUDIO_IO_Write(addr, 0x420, 0);  /* stereo unmute after DMA and readback */
    return AUDIO_IO_Read(addr, 0x420) == 0;
}

void line_codec_mute(void)
{
    AUDIO_IO_Write(AUDIO_I2C_ADDRESS, 0x420, 0x0200);
}
