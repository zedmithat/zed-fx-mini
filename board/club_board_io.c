/* Compile the unmodified BSP here so the report accessor shares its private
   I2C3 handle, timeout handling and recovery with the codec and touch driver. */
#include "stm32746g_discovery.c"
#include "club_touch_report.h"

bool club_read_touch_report(uint8_t report[CLUB_REPORT_BYTES])
{
    return I2Cx_ReadMultiple(&hI2cAudioHandler, TS_I2C_ADDRESS, 0x02,
                             I2C_MEMADD_SIZE_8BIT, report, CLUB_REPORT_BYTES)==HAL_OK;
}
