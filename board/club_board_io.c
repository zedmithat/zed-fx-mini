/* Compile the unmodified BSP here so the report accessor shares its private
   I2C3 handle, timeout handling and recovery with the codec and touch driver. */
#include "stm32746g_discovery.c"
#include "club_touch_report.h"
#include "stm32746g_discovery_ts.h"

bool club_touch_probe(void)
{
    uint8_t id=0;
    return I2Cx_ReadMultiple(&hI2cAudioHandler,TS_I2C_ADDRESS,FT5336_CHIP_ID_REG,
                             I2C_MEMADD_SIZE_8BIT,&id,1)==HAL_OK && id==FT5336_ID_VALUE;
}

bool club_read_touch_report(uint8_t report[CLUB_REPORT_BYTES])
{
    static bool started;
    if (!started) {
        /* Ignore an uninitialized TD_STAT without reading 30 unused bytes.
           Never pair a preliminary count with coordinates from a later frame. */
        if (I2Cx_ReadMultiple(&hI2cAudioHandler,TS_I2C_ADDRESS,0x02,
                              I2C_MEMADD_SIZE_8BIT,report,1)!=HAL_OK) return false;
        if (report[0]==0xff) return true;
        started=true;
    }
    return I2Cx_ReadMultiple(&hI2cAudioHandler, TS_I2C_ADDRESS, 0x02,
                             I2C_MEMADD_SIZE_8BIT, report, CLUB_REPORT_BYTES)==HAL_OK;
}
