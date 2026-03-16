#ifndef __UART_H
#define __UART_H
#include "hal_data.h"
#include "stdio.h"
void uart7_callback(uart_callback_args_t *p_args);
void uart7_wait_for_rx(void);
int fputc(int ch,FILE* f);
int fgetc(FILE* f);
void uart7_wait_for_tx(void);
void uart_init(void);
#endif