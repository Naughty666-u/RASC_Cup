#include "GPT.h"
#include "uart.h"
#include "Systick.h"
#include "led.h"
static volatile bool g_GPT_overflow=false;
uint32_t count=0;
void GPT_Init(void)
{
    fsp_err_t err=g_timer0.p_api->open(g_timer0.p_ctrl,g_timer0.p_cfg);
    if(FSP_SUCCESS!=err)
    {
         printf("timer0 open failed\r\n");
    }
	// 【必须添加这一步】启动定时器！
    err = g_timer0.p_api->start(g_timer0.p_ctrl);
    if(FSP_SUCCESS != err)
    {
         printf("timer0 start failed\r\n");
    }
}

//中断回调函数
void gpt_timer0_callback(timer_callback_args_t *p_args)
{
    switch (p_args->event)
    {
    case TIMER_EVENT_CYCLE_END:
        g_GPT_overflow=true;
        count++;
	    if(count>=100000)
		{
			count=0;
		
		}
        if(count%1000==0)
        {
            led_chag();
        }

        
        /* code */
        break;
    
    default:
        break;
    }



}


static void GPTDrvWaitOverflow(void)
{
    while(!g_GPT_overflow);
    g_GPT_overflow=false;

}
/*
此程序中目的是为了实现LED灯每1s翻转一次，之前的延时测试代码在RASC中设置进入中断时间周期为1us
但是如果在保持这个中断时间周期的化，CPU将每1us进入一次中断频繁进入中断
所以我在RASC中将中断周期设置为1ms
要使用下面这个延时函数将需要重新进行改写
*/

// void GPTDrvUDelay(uint32_t time)
// {
//     //定时器的时钟源为PCLKD,可以看FSP配置中其时钟频率为100MHZ,所以在其乘以100之后其计数周期为1us
//     fsp_err_t err=g_timer0.p_api->periodSet(g_timer0.p_ctrl,time*100);
//     if (FSP_SUCCESS != err)
//         printf("timer0 periodSet failed\r\n");
//     err=g_timer0.p_api->reset(g_timer0.p_ctrl);
//     if (FSP_SUCCESS != err)
//         printf("timer0 reset failed\r\n");
//     err=g_timer0.p_api->start(g_timer0.p_ctrl);
//     if (FSP_SUCCESS != err)
//         printf("timer0 start failed\r\n");
//     GPTDrvWaitOverflow();
// }

void GPTAppTest(void)
{

    uart_init();
    SystickInit();
    GPT_Init();

    while(1)
    {
        

    }

    
    


}