#include "led.h"


bsp_io_level_t level=0;

void led_proc(void)
{
   
	bsp_io_level_t level_1 = BSP_IO_LEVEL_LOW;
    bsp_io_level_t level_2 =BSP_IO_LEVEL_HIGH;
    
	g_ioport.p_api->pinRead(g_ioport.p_ctrl,BSP_IO_PORT_00_PIN_00,&level);
	// 让P400引脚输出level电平
	g_ioport.p_api->pinWrite(g_ioport.p_ctrl, BSP_IO_PORT_04_PIN_00, level_1);   
	// 延时1秒
	R_BSP_SoftwareDelay(100, BSP_DELAY_UNITS_MILLISECONDS);
	// 电平反转
	g_ioport.p_api->pinWrite(g_ioport.p_ctrl, BSP_IO_PORT_04_PIN_00, level_2);
	// 延时1秒
	R_BSP_SoftwareDelay(100, BSP_DELAY_UNITS_MILLISECONDS);
    


}
void led_chag(void)
{
   level=!level;
	g_ioport.p_api->pinWrite(g_ioport.p_ctrl, BSP_IO_PORT_04_PIN_00, level);

}

