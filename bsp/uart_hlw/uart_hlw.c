#include "uart_hlw.h"
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <math.h>

#include "bsp_debug_uart.h"
#include "circle_buf.h"
#include "cJSON_handle.h"
#include "appliance_identification.h"
#include "event_detector.h"
#include "Systick.h"
#include "log.h"

/* 姣忚矾鎻掑瓟浜嬩欢妫€娴嬪櫒 */
static EventDetector_t g_evt_det[4];
static bool g_evt_inited = false;

/* BL0942 鐢垫祦閲忕▼閰嶇疆锛堜笌妯″潡鍨嬪彿涓€鑷达細10A/20A锛?*/
#define MAX_C 20

/* 鍔熺巼杩囨护闃堝€?*/
#define LOW_POWER_THRESHOLD_W 6.0f
#define MAX_VALID_POWER_W 5000.0f
#define POWER_UPLOAD_DELTA_W 10.0f

/* 浣庡姛鑰楁棩蹇楄妭娴佹椂闂存埑锛岄伩鍏嶄覆鍙ｅ埛灞?*/
static uint32_t g_lowpower_log_tick[4] = {0};

/* UART3 鍙戦€佸畬鎴愭爣蹇?*/
static volatile int g_uart5_tx_complete = 0;

extern circle_buf_t g_BL0942_rx_buf;

/* BL0942 璇诲彇鍛戒护锛?x58 0xAA */
uint8_t com_data[2] = {0x58, 0xAA};

/* CH444 閫夋嫨鑴氾細IN1=P603锛孖N0=P602 */
#define CH444_IN1_PIN BSP_IO_PORT_07_PIN_03
#define CH444_IN0_PIN BSP_IO_PORT_07_PIN_00

#define BL0942_FRAME_LEN         23U
#define BL0942_RX_TIMEOUT_MS     40U

typedef enum
{
    BL_STATE_IDLE = 0,
    BL_STATE_WAIT_FRAME,
} bl_poll_state_t;

static volatile uint8_t g_bl0942_rx_frame[BL0942_FRAME_LEN] = {0};
static volatile uint8_t g_bl0942_rx_count = 0;
static volatile bool g_bl0942_frame_ready = false;
static volatile bl_poll_state_t g_bl_poll_state = BL_STATE_IDLE;
static volatile uint8_t g_active_channel = 0;
static volatile uint32_t g_bl_deadline_tick = 0;

extern PowerStrip_t g_strip;

static bool socket_name_is_placeholder(const char *name)
{
    if ((name == NULL) || (name[0] == '\0'))
    {
        return true;
    }

    return (strcmp(name, "Idle") == 0) ||
           (strcmp(name, "None") == 0) ||
           (strcmp(name, "Unknown") == 0) ||
           (strcmp(name, "Unknown Device") == 0) ||
           (strcmp(name, "SD Error") == 0) ||
           (strcmp(name, "Detecting...") == 0) ||
           (strcmp(name, "LowPower") == 0);
}

//鎴戜滑浣跨敤浜咰H444G鏉ュ疄鐜颁竴涓覆鍙ｅ垎鏃跺鐢ㄥ疄鐜板洓涓狟L0942鑳藉姝ｅ父閲囬泦鐢ㄧ數鍣ㄥ弬鏁?//閫夋嫨鍝竴涓彃搴х殑BL042鑳藉姝ｅ父宸ヤ綔
static void CH444_Select_Channel(uint8_t channel)
{
    /* channel: 0..3 -> IN1/IN0: 00/01/10/11 */
    bsp_io_level_t in0 = (channel & 0x01U) ? BSP_IO_LEVEL_HIGH : BSP_IO_LEVEL_LOW;
    bsp_io_level_t in1 = (channel & 0x02U) ? BSP_IO_LEVEL_HIGH : BSP_IO_LEVEL_LOW;

    g_ioport.p_api->pinWrite(g_ioport.p_ctrl, CH444_IN0_PIN, in0);
    g_ioport.p_api->pinWrite(g_ioport.p_ctrl, CH444_IN1_PIN, in1);
}

static void BL0942_Rx_Reset(void)
{
    g_bl0942_rx_count = 0;
    g_bl0942_frame_ready = false;
    memset((void *)g_bl0942_rx_frame, 0, sizeof(g_bl0942_rx_frame));
}

void GPTDrvInit_elc(void)
{
    fsp_err_t err = g_timer0.p_api->open(g_timer0.p_ctrl, g_timer0.p_cfg);
    if (FSP_SUCCESS != err)
    {
        LOGE("timer0 open failed\r\n");
    }

    err = g_timer0.p_api->enable(g_timer0.p_ctrl);
    if (FSP_SUCCESS != err)
    {
        LOGE("timer0 enable failed\r\n");
    }
}

void ELCDrvInit(void)
{
    fsp_err_t err = g_elc.p_api->open(g_elc.p_ctrl, g_elc.p_cfg);
    if (FSP_SUCCESS != err)
    {
        LOGE("Elc open failed\r\n");
        return;
    }

    err = g_elc.p_api->enable(g_elc.p_ctrl);
    if (FSP_SUCCESS != err)
    {
        LOGE("Elc enable failed\r\n");
        return;
    }
}

/* BL0942 瀵瑰簲 UART3 鍒濆鍖?*/
void BL0942_UART3_Init(void)
{
    fsp_err_t err = g_uart5.p_api->open(g_uart5.p_ctrl, g_uart5.p_cfg);
    if (FSP_SUCCESS != err)
    {
        LOGE("uart_hlw open failed\r\n");
    }
    else
    {
        LOGI("uart_hlw open success\r\n");
    }
}

void gpt_uart_callback(timer_callback_args_t *p_args)
{
    FSP_PARAMETER_NOT_USED(p_args);
}

void uart5_callback(uart_callback_args_t *p_args)
{
    switch (p_args->event)
    {
        case UART_EVENT_TX_COMPLETE:
        {
            g_uart5_tx_complete = 1; /*鍙戦€佹寚浠ゅ畬姣曞皢鏍囧織浣嶇疆涓?*/
            break;
        }

        case UART_EVENT_RX_CHAR:
        {
            /*濡傛灉鐜板湪杞BL0942鐘舵€佷笉澶勪簬绛夊緟甯ф椂鍒伙紝灏辫嚜鍔ㄩ€€鍑猴紝鍥犱负杩欐椂鍊欏崟鐗囨満閮芥病鏈夊彂閫佹寚浠ょ粰BL0942*/
            if (g_bl_poll_state != BL_STATE_WAIT_FRAME)
            {
                return;
            }

            /*BL0942澶勪簬绛夊緟甯ф椂鍒?/
            if (g_bl0942_rx_count < BL0942_FRAME_LEN)
            {
                g_bl0942_rx_frame[g_bl0942_rx_count++] = (uint8_t)p_args->data;
                /*姣忔帴鏀跺埌涓€涓狟L0942鍙戦€佽繃鏉ョ殑瀹屾暣鏁版嵁鍖咃紝灏卞皢鍑嗗灏辩华鏍囧織浣嶇疆涓簍rue锛屾彁閱掑崟鐗囨満鍙互寮€濮嬭В鏋愭暟鎹寘*/
                if (g_bl0942_rx_count >= BL0942_FRAME_LEN)
                {
                    g_bl0942_frame_ready = true;
                }
            }
            break;
        }

        default:
            break;
    }
}

/* 涓诲姩鍚?BL0942 鍙戣捣涓€娆℃暟鎹鍙?*/
void Send_com(void)
{
    g_uart5_tx_complete = 0;
    g_uart5.p_api->write(g_uart5.p_ctrl, com_data, 2);
}

//Bl0942杞浠诲姟
void BL0942_Poll_Task(void)
{
    uint32_t now = HAL_GetTick();//鑾峰彇褰撳墠鏃堕棿

    switch (g_bl_poll_state)
    {
        case BL_STATE_IDLE:
        {
            /* 鍒囧埌褰撳墠閫氶亾骞舵竻鐞嗘棫甯э紝闃叉涓茶矾姹℃煋 */
            CH444_Select_Channel(g_active_channel);
            BL0942_Rx_Reset();

            /*鍙戦€佹寚浠よ瀵瑰簲鐨凚L0942姝ｅ父宸ヤ綔*/
            Send_com();
            g_bl_deadline_tick = now + BL0942_RX_TIMEOUT_MS;
            g_bl_poll_state = BL_STATE_WAIT_FRAME;
            break;
        }

        case BL_STATE_WAIT_FRAME:
        {
            if (g_bl0942_frame_ready)
            {
                uint8_t frame[BL0942_FRAME_LEN];
                /*姣忔帴鏀跺埌涓€涓畬鏁寸殑鏁版嵁鍖呭氨鍏堣繘琛屾嫹璐濓紝闃叉涓㈠け*/
                memcpy(frame, (const void *)g_bl0942_rx_frame, BL0942_FRAME_LEN);

                /*澶勭悊鍝竴涓彃搴у彂鏉ョ殑鏁版嵁鍖呰繘琛岃В鏋愶紝骞朵紶鍏ュ搴旂殑鎻掑骇鍙?/
                Data_Processing(frame, g_active_channel);
                
                /*鍒囨崲涓嬩竴涓彃搴т笂鎶ユ暟鎹寘杩涜瑙ｆ瀽锛屽苟灏嗚疆璇㈢姸鎬佺疆涓虹瓑寰?/
                g_active_channel = (uint8_t)((g_active_channel + 1U) & 0x03U);
                g_bl_poll_state = BL_STATE_IDLE;
            }
            else if ((int32_t)(now - g_bl_deadline_tick) >= 0)
            {
                LOGW("[BL] timeout ch=%u rx=%u\r\n",
                     (unsigned)(g_active_channel + 1U),
                     (unsigned)g_bl0942_rx_count);
                g_active_channel = (uint8_t)((g_active_channel + 1U) & 0x03U);
                g_bl_poll_state = BL_STATE_IDLE;
            }
            break;
        }

        default:
            g_bl_poll_state = BL_STATE_IDLE;
            break;
    }
}

/*
 * BL0942 鍘熷甯цВ鏋愶細
 * 1. 鏍￠獙鍜屾牎楠? * 2. 璁＄畻鐢垫祦/鐢靛帇/鏈夊姛鍔熺巼/鍔熺巼鍥犳暟/鐢甸噺
 * 3. 鏇存柊鍏ㄥ眬鍔熺巼鐘舵€? * 4. 瑙﹀彂浜嬩欢妫€娴嬩笌璇嗗埆寮曟搸
 */
void Data_Processing(unsigned char *data, uint8_t index)
{
    if (index >= 4) return;

    uint8_t i = 0, check_num = 0;
    uint32_t count = 88;
    uint32_t V_REG = 0, PF_COUNT = 0;
    int32_t C_REG = 0, P_REG = 0;
    double V1 = 0, C1 = 0, P1 = 0, P2 = 0, P3 = 0, E_con = 0;

    /* 绱姞鍓?22 瀛楄妭鐢ㄤ簬鏍￠獙鐮佽绠?*/
    for (i = 0; i < 22; i++)
    {
        count = count + data[i];
    }

    /* 鍙栧弽寰楀埌鏍￠獙鐮?*/
    check_num = ~(count & 0xFF);
     /*濡傛灉鏍￠獙姝ｇ‘灏辫繘琛岃В绠楃敤鐢靛櫒鐢靛弬*/
    if (check_num == data[22])
    {
        /* 鐢垫祦瀵勫瓨鍣紙鏈夌鍙凤級 */
        C_REG = data[3] * 65536 + data[2] * 256 + data[1];
        if (data[3] & 0x80)
        {
            C_REG = -(16777216 - C_REG);
        }

        if (MAX_C == 10)
        {
            C1 = C_REG * 1.218 / (305978 * 3);
        }
        else
        {
            C1 = C_REG * 1.218 / (305978);
        }

        /* 鐢靛帇瀵勫瓨鍣?*/
        V_REG = data[6] * 65536 + data[5] * 256 + data[4];
        V1 = V_REG * 1.218 * 1950.51 / 37734390;

        /* 瑙嗗湪鍔熺巼 */
        P2 = V1 * C1;

        /* 鏈夊姛鍔熺巼瀵勫瓨鍣紙鏈夌鍙凤級 */
        P_REG = data[12] * 65536 + data[11] * 256 + data[10];
        if (data[12] & 0x80)
        {
            P_REG = -(16777216 - P_REG);
        }

        if (MAX_C == 10)
        {
            P1 = P_REG * 1.218 * 1.218 * 1950.51 / 5411610;
        }
        else
        {
            P1 = P_REG * 1.218 * 1.218 * 1950.51 / 1803870;
        }

        /* 鍔熺巼鍥犳暟 = 鏈夊姛 / 瑙嗗湪 */
        if (P2 != 0)
        {
            P3 = P1 / P2;
        }

        /* 鐢甸噺鑴夊啿璁℃暟 */
        PF_COUNT = data[15] * 65536 + data[14] * 256 + data[13];
        if (MAX_C == 10)
        {
            E_con = PF_COUNT / 16051.896;
        }
        else
        {
            E_con = PF_COUNT / 5350.632;
        }

        (void)E_con; /* 褰撳墠娴佺▼鏈娇鐢紝淇濈暀璁＄畻缁撴灉渚夸簬鍚庣画鎵╁睍 */
    }
    else
    {
        LOGW("Check Error\r\n");
    }

    if (check_num == data[22])
    {
        float p_used = (P1 >= 0.0) ? (float)P1 : (float)(-P1);
        /*鍒锋柊鍓嶄竴鍒荤敤鐢靛櫒鍔熺巼*/
        float p_prev = g_strip.sockets[index].power;

        /* 寮傚父鍔熺巼杩囨护锛岄伩鍏嶆薄鏌撹瘑鍒姸鎬?*/
        if (p_used > MAX_VALID_POWER_W)
        {
            LOGW("[PWR] drop abnormal power: %.2fW\r\n", p_used);
            AI_Reset(index);
            EventDetector_Init(&g_evt_det[index]);
            return;
        }

        /* 1) 鏇存柊璇ヨ矾瀹炴椂鍔熺巼 */
        g_strip.sockets[index].power = p_used;
        if (fabsf(p_used - p_prev) >= POWER_UPLOAD_DELTA_W)
        {
            request_status_upload();
        }

        /* 2) 鏇存柊鍏ㄥ眬鐢靛帇 */
        g_strip.voltage = (float)V1;

        /* 3) 閲嶆柊璁＄畻鎬诲姛鐜?鎬荤數娴侊紙浠呯粺璁?on=true 鐨勬彃搴э紝閬垮厤缃戦〉鍙ｅ緞鍐茬獊锛?*/
        float temp_p_sum = 0.0f;
        float temp_c_sum = 0.0f;
        for (int j = 0; j < 4; j++)
        {
            //濡傛灉鎻掑骇寮€鍏虫病寮€灏辩洿鎺ュ拷鐣ュ叾鍔熺巼锛屼笉璁″叆鎬诲姛鐜?            if (!g_strip.sockets[j].on)
            {
                continue;
            }

            temp_p_sum += g_strip.sockets[j].power;
            if (g_strip.voltage > 1.0f)
            {
                temp_c_sum += (g_strip.sockets[j].power / g_strip.voltage);
            }
        }
        g_strip.total_power = temp_p_sum;
        g_strip.total_current = temp_c_sum;

        /* 浣庡姛鑰楀綊绫伙細涓嶈繘鍏ヨ瘑鍒?*/
        if (g_strip.sockets[index].on && g_strip.sockets[index].power < LOW_POWER_THRESHOLD_W)
        {
            uint32_t now_tick = HAL_GetTick();
            if (now_tick - g_lowpower_log_tick[index] >= 3000U)
            {
                g_lowpower_log_tick[index] = now_tick;
                LOGI("[LP] socket=%d power=%.2fW (skip AI)\r\n", index, g_strip.sockets[index].power);
            }

             /*濡傛灉妫€娴嬪埌杩欐槸涓€涓綆鍔熻€楄澶囷紝鑰屼笖涔嬪墠杩樻病琚爣鎴?LowPower锛岄偅灏卞厛涓婃姤鐘舵€?/

            if (socket_name_is_placeholder(g_strip.sockets[index].device_name) &&
                (strcmp(g_strip.sockets[index].device_name, "LowPower") != 0))
            {
                strncpy(g_strip.sockets[index].device_name, "LowPower", sizeof(g_strip.sockets[index].device_name) - 1);
                g_strip.sockets[index].device_name[sizeof(g_strip.sockets[index].device_name) - 1] = '\0';
                request_status_upload();
            }

            AI_Reset(index);
            EventDetector_Init(&g_evt_det[index]);
            return;
        }

        /* OFF->ON 浜嬩欢妫€娴嬶細鍐冲畾鏄惁瑙﹀彂閲囨牱绐楀彛 */
        bool need_trigger = EventDetector_Update(&g_evt_det[index],
                                                 g_strip.sockets[index].on,
                                                 p_used,
                                                 HAL_GetTick());
        /*妫€娴嬪埌鏈夌敤鐢靛櫒鎻掍笂锛岃Е鍙戠敤鐢靛櫒璇嗗埆*/
        if (need_trigger)
        {
            AI_Trigger_Sampling(index);
        }

        /* 鎺ㄨ繘璇嗗埆鐘舵€佹満 */
        AI_Recognition_Engine(index, p_used, (float)V1, (float)C1, (float)P3);

        /* 闀挎椂闂翠綆鍔熺巼 OFF 鏀舵暃鍚庯紝鏄剧ず鍥炲埌 None */
        if (g_strip.sockets[index].on && g_evt_det[index].state == EVT_STATE_OFF)
        {
            if (g_strip.sockets[index].power < 1.0f && g_evt_det[index].off_cnt >= 3)
            {
                if (socket_name_is_placeholder(g_strip.sockets[index].device_name))
                {
                    strncpy(g_strip.sockets[index].device_name, "None", sizeof(g_strip.sockets[index].device_name) - 1);
                    g_strip.sockets[index].device_name[sizeof(g_strip.sockets[index].device_name) - 1] = '\0';
                }
                AI_Reset(index);
                request_status_upload();
            }
        }
    }
}

void uart_hlw_init(void)
{
    

    ELCDrvInit();
    GPTDrvInit_elc();
    BL0942_UART3_Init();
    CH444_Select_Channel(0);
    BL0942_Rx_Reset();
    g_bl_poll_state = BL_STATE_IDLE;
    g_active_channel = 0;

    if (!g_evt_inited)
    {
        for (int i = 0; i < 4; i++)
        {
            EventDetector_Init(&g_evt_det[i]);
        }
        g_evt_inited = true;
    }
}

/* 闅忔満璐熻浇妯℃嫙锛堣皟璇曠敤閫旓級 */
void Simulation_Random_Load_Test(void)
{
    /* 妯℃嫙鐢靛帇娉㈠姩 218.0V ~ 222.0V */
    g_strip.voltage = 218.0f + (float)(rand() % 41) / 10.0f;

    float base_p[4]  = {150.0f, 15.0f, 2.0f, 40.0f};
    float range_p[4] = {20.0f, 2.0f, 0.5f, 5.0f};

    float power_sum = 0.0f;

    for (int i = 0; i < 4; i++)
    {
        if (g_strip.sockets[i].on)
        {
            float noise = (float)(rand() % (int)(range_p[i] * 10)) / 10.0f;
            g_strip.sockets[i].power = base_p[i] + (noise - (range_p[i] / 2.0f));
            power_sum += g_strip.sockets[i].power;
        }
        else
        {
            g_strip.sockets[i].power = 0.0f;
        }
    }

    g_strip.total_power = power_sum;
    g_strip.total_current = g_strip.total_power / g_strip.voltage;
}


