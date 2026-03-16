#include "uart.h"


static volatile int g_uart7_tx_complete=0;
static volatile int g_uart7_rx_complete=0;



void uart_init(void)
{
	fsp_err_t err;
	err=g_uart7.p_api->open(g_uart7.p_ctrl,g_uart7.p_cfg);

}
//���� FSP (����� + �¼��ַ�ģʽ): ���� FSP ֻ��һ���ص������ӿڣ������� RASC ������Ǹ����� uart7_callback����

//���۷�����ʲô��������ɡ�������ɡ����մ���֡���󣩣��������ͬһ�� uart7_callback��

//�����ͨ�� p_args->event ������� switch case ���жϵ��׷�����ʲô�¡�

//�ص㣺���ͳһ�����ڹ��������ģ��������ڲ��߼�����΢����һ�㡣
void uart7_callback(uart_callback_args_t *p_args)
{
	switch(p_args->event)
	{
		//����˵��������˷�������ȫ��������������־λ��Ϊ1
		case UART_EVENT_TX_COMPLETE:
		{
			g_uart7_tx_complete=1;
			break;
		
		}
		
		//����˵��������˽�������ȫ��������������־λ��Ϊ1
		case UART_EVENT_RX_COMPLETE:
		{
			g_uart7_rx_complete=1;
			break;
		
		}
		default :
			break;
		
	
	
	}


}

void uart7_wait_for_tx(void)
{
	while(!g_uart7_tx_complete)
	{
	
	}
	g_uart7_tx_complete=0;


}

void uart7_wait_for_rx(void)
{
	while(!g_uart7_rx_complete)
	{
	
	}
	g_uart7_rx_complete=0;


}

int fputc(int ch,FILE* f)
{
	(void)f;
	
	/*���������ַ�*/
	g_uart7.p_api->write(g_uart7.p_ctrl,(uint8_t const* const)&ch,1);
	
	/*�ȴ��������*/
    uart7_wait_for_tx();
	
	return ch;

}

int fgetc(FILE* f)
{
	uint8_t ch;
	(void)f;
	
	
	/*���������ַ�*/
	g_uart7.p_api->read(g_uart7.p_ctrl,&ch,1);
	
	
	/*�ȴ��������*/
	uart7_wait_for_rx();
	{
		fputc(ch,NULL);

		if(ch=='\r')
		{
			fputc('\n',NULL);


		}
	
    }
	
	return (int)ch;


}
