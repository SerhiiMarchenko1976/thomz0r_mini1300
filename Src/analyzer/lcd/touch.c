#include "touch.h"
#include "stm32746g_discovery_ts.h"
#include "stm32746g_discovery_lcd.h"
#include "lcd.h"
#include "config.h"
#include "netmain.h"
#include "help.h" //2.3

void TOUCH_Init(void)
{
    BSP_TS_Init(FT5336_MAX_WIDTH, FT5336_MAX_HEIGHT);
}

static uint32_t wakeup_touch(void)
{
    extern volatile uint32_t autosleep_timer;
    autosleep_timer = CFG_GetParam(CFG_PARAM_LOWPWR_TIME);
    if (LCD_IsOff())
    {
        BSP_LCD_DisplayOn();
        TS_StateTypeDef ts = { 0 };
        do
        {
            BSP_TS_GetState(&ts);
        } while (ts.touchDetected);
        return 1;
    }
    return 0;
}

uint8_t TOUCH_Poll(LCDPoint* pCoord)
{
    uint16_t vx, vy;
    if (NET_TouchVirtual(&vx, &vy))
    {//1.0G : touch sent from the web page
        if (wakeup_touch())
            return 0;
        if (HELP_TouchHook(vx, vy))
            return 0; //2.3 : touch on the "?" button, help was shown
        pCoord->x = vx;
        pCoord->y = vy;
        return 1;
    }
    TS_StateTypeDef ts = { 0 };
    BSP_TS_GetState(&ts);
    if (ts.touchDetected)
    {
        if (wakeup_touch())
            return 0;
        if (HELP_TouchHook(ts.touchX[0], ts.touchY[0]))
            return 0; //2.3 : touch on the "?" button, help was shown
        pCoord->x = ts.touchX[0];
        pCoord->y = ts.touchY[0];
    }
    return ts.touchDetected;
}

uint8_t TOUCH_IsPressed(void)
{
    uint16_t vx, vy;
    if (NET_TouchVirtual(&vx, &vy))
        return wakeup_touch() ? 0 : 1;
    TS_StateTypeDef ts = { 0 };
    BSP_TS_GetState(&ts);
    if (ts.touchDetected)
    {
        if (wakeup_touch())
            return 0;
    }
    return ts.touchDetected;
}

//KD8CEC
int GetTouchIndex(LCDPoint pt, const int checkButtons[][4], int checkCount)
{
    #define TOUCH_TOP_MARGIN 5
    int rst = -1;

    for (int i = 0; i < checkCount; i++)
    {
        if (pt.x >= checkButtons[i][BUTTON_LEFT] && pt.x <= checkButtons[i][BUTTON_RIGHT] &&
            pt.y + TOUCH_TOP_MARGIN >= checkButtons[i][BUTTON_TOP] && pt.y <= checkButtons[i][BUTTON_BOTTOM])
        {

            return i;
        }
    }
    return -1;
}


