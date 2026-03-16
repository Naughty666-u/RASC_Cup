#ifndef __GPT_H
#define __GPT_H

#include "hal_data.h"
void GPT_Init(void);
void gpt_timer0_callback(timer_callback_args_t *p_args);
static void GPTDrvWaitOverflow(void);
// void GPTDrvUDelay(uint32_t time);
void GPTAppTest(void);

#endif