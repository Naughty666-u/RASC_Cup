#include "Systick.h"
#include "uart.h"
volatile uint32_t dwTick=0;
#define HAL_MAX_DELAY 0xFFFFFFU

//systick初始化
fsp_err_t SystickInit(void)
{
    //获取处理器时钟uwSysclk
    uint32_t uwSysclk=R_BSP_SourceClockHzGet(FSP_PRIV_CLOCK_PLL);
    //计数周期为uwSysclk/1000,即为1ms
    if(SysTick_Config(uwSysclk/1000)!=0)
    {
        return FSP_ERR_ASSERTION;
    }
    return FSP_SUCCESS;

}

void SysTick_Handler(void)
{
    dwTick+=1;

}

uint32_t HAL_GetTick(void)
{
    return dwTick;

}

//ms级延时
void HAL_Delay(uint32_t dwTime)
{
    uint32_t dWstart=dwTick;
    uint32_t dwWait=dwTime;
    if(dwWait<HAL_MAX_DELAY)
    {
        dwWait+=(uint32_t)(1);

    }

    while((dwTick-dWstart)<dwWait)
    {

    }


}
//测试函数
void SystickAppTest(void)
{
    uint8_t ucCount=5;
    uint32_t dwLastTick=0,dwCurtick=0;
    bsp_io_level_t nLevel=BSP_IO_LEVEL_LOW;
    while(ucCount--)
    {
        dwLastTick=HAL_GetTick();
        HAL_Delay(1000);
        dwCurtick=HAL_GetTick();
        g_ioport.p_api->open(g_ioport.p_ctrl,g_ioport.p_cfg);

        g_ioport.p_api->pinWrite(g_ioport.p_ctrl,BSP_IO_PORT_04_PIN_00,nLevel);
        nLevel=!nLevel;
        printf("Before delay tick: %d\t After delay tick: %d\r\n", (int)dwLastTick, (int)dwCurtick);

    }
    

}