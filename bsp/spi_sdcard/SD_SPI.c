#include "SD_SPI.h"

#include <stdio.h>
#include <string.h>

#include "ff.h"
#include "Systick.h"
#include "r_spi.h"

#define SD_SPI_CS_PIN                BSP_IO_PORT_02_PIN_05
#define SD_SPI_CD_PIN                BSP_IO_PORT_06_PIN_06
#define SD_SPI_CD_ACTIVE_LEVEL       BSP_IO_LEVEL_LOW
#define SD_SPI_USE_CD_PIN            (0)
#define SD_SPI_BLOCK_SIZE            512U
#define SD_SPI_INIT_TIMEOUT_MS       1000U
#define SD_SPI_TOKEN_TIMEOUT_MS      200U
#define SD_SPI_BUSY_TIMEOUT_MS       500U
#define SD_SPI_INIT_BITRATE          200000U
#define SD_SPI_TRANSFER_BITRATE      8000000U
#define SD_SPI_EXP_PATH              "1:sd_spi_exp.txt"
#define SD_SPI_EXP_RW_LOOPS          20U
#define SD_SPI_EXP_REMOVAL_POLL_MS   500U

#define SD_CMD0                      (0U)
#define SD_CMD8                      (8U)
#define SD_CMD16                     (16U)
#define SD_CMD17                     (17U)
#define SD_CMD9                      (9U)
#define SD_CMD24                     (24U)
#define SD_CMD55                     (55U)
#define SD_CMD58                     (58U)
#define SD_ACMD41                    (41U)

#define SD_R1_IDLE_STATE             (0x01U)
#define SD_DATA_TOKEN_SINGLE         (0xFEU)
#define SD_DATA_RESP_MASK            (0x1FU)
#define SD_DATA_RESP_ACCEPTED        (0x05U)

typedef enum e_sd_spi_card_type
{
    SD_SPI_CARD_UNKNOWN = 0,
    SD_SPI_CARD_SDSC_V1,
    SD_SPI_CARD_SDSC_V2,
    SD_SPI_CARD_SDHC
} sd_spi_card_type_t;

static volatile bool              g_spi_transfer_done = false;
static volatile spi_event_t       g_spi_event = SPI_EVENT_TRANSFER_ABORTED;
static bool                       g_spi_opened = false;
static bool                       g_sd_io_ready = false;
static bool                       g_sd_high_speed_enabled = false;
static sd_spi_info_t              g_sd_info = {0};
static spi_cfg_t                  g_sd_spi_cfg;
static spi_extended_cfg_t         g_sd_spi_ext_cfg;
static uint8_t                    g_sd_test_tx_buf[SD_SPI_BLOCK_SIZE];
static uint8_t                    g_sd_test_rx_buf[SD_SPI_BLOCK_SIZE];
static uint8_t                    g_sd_test_bak_buf[SD_SPI_BLOCK_SIZE];
static FATFS                      g_sd_exp_fs;
static FIL                        g_sd_exp_fil;
static uint8_t                    g_sd_exp_sector_buf[SD_SPI_BLOCK_SIZE];
static char                       g_sd_exp_file_buf[128];

static void sd_spi_restore_info(bool initialized,
                                bool high_capacity,
                                uint8_t card_type,
                                const uint8_t * ocr,
                                uint32_t sector_count,
                                uint32_t erase_sector_count)
{
    g_sd_info.initialized = initialized;
    g_sd_info.high_capacity = high_capacity;
    g_sd_info.card_type = card_type;
    memcpy(g_sd_info.ocr, ocr, sizeof(g_sd_info.ocr));
    g_sd_info.sector_count = sector_count;
    g_sd_info.erase_sector_count = erase_sector_count;
}

static void sd_spi_mark_not_ready(void)
{
    g_sd_info.initialized = false;
    g_sd_info.high_capacity = false;
    g_sd_info.card_type = SD_SPI_CARD_UNKNOWN;
    memset(g_sd_info.ocr, 0, sizeof(g_sd_info.ocr));
    g_sd_info.sector_count = 0U;
    g_sd_info.erase_sector_count = 0U;
}

static fsp_err_t sd_spi_prepare_io(void)
{
    if (g_sd_io_ready)
    {
        return FSP_SUCCESS;
    }

    fsp_err_t err = g_ioport.p_api->pinCfg(g_ioport.p_ctrl,
                                           SD_SPI_CS_PIN,
                                           (uint32_t) IOPORT_CFG_PORT_DIRECTION_OUTPUT |
                                           (uint32_t) IOPORT_CFG_PORT_OUTPUT_HIGH);
    if (FSP_SUCCESS != err)
    {
        return err;
    }

#if SD_SPI_USE_CD_PIN
    err = g_ioport.p_api->pinCfg(g_ioport.p_ctrl,
                                 SD_SPI_CD_PIN,
                                 (uint32_t) IOPORT_CFG_PORT_DIRECTION_INPUT |
                                 (uint32_t) IOPORT_CFG_PULLUP_ENABLE);
    if (FSP_SUCCESS != err)
    {
        return err;
    }
#endif

    g_sd_io_ready = true;
    return FSP_SUCCESS;
}

static void sd_spi_cs_high(void)
{
    (void) g_ioport.p_api->pinWrite(g_ioport.p_ctrl, SD_SPI_CS_PIN, BSP_IO_LEVEL_HIGH);
}

static void sd_spi_cs_low(void)
{
    (void) g_ioport.p_api->pinWrite(g_ioport.p_ctrl, SD_SPI_CS_PIN, BSP_IO_LEVEL_LOW);
}

bool SD_SPI_IsCardInserted(void)
{
    bsp_io_level_t level = BSP_IO_LEVEL_HIGH;

    if (FSP_SUCCESS != sd_spi_prepare_io())
    {
        return false;
    }

#if !SD_SPI_USE_CD_PIN
    return true;
#else
    if (FSP_SUCCESS != g_ioport.p_api->pinRead(g_ioport.p_ctrl, SD_SPI_CD_PIN, &level))
    {
        return false;
    }

    return (level == SD_SPI_CD_ACTIVE_LEVEL);
#endif
}

static fsp_err_t sd_spi_apply_bitrate(uint32_t bitrate)
{
    rspck_div_setting_t spck_div = {0};
    fsp_err_t err = R_SPI_CalculateBitrate(bitrate, &spck_div);

    if (FSP_SUCCESS != err)
    {
        return err;
    }

    if (!g_spi_opened)
    {
        g_sd_spi_cfg = g_spi0_cfg;
        g_sd_spi_ext_cfg = *((spi_extended_cfg_t const *) g_spi0_cfg.p_extend);
        g_sd_spi_cfg.p_extend = &g_sd_spi_ext_cfg;
    }
    else
    {
        err = g_spi0.p_api->close(g_spi0.p_ctrl);
        if (FSP_SUCCESS != err)
        {
            g_spi_opened = false;
            return err;
        }
        g_spi_opened = false;
    }

    g_sd_spi_ext_cfg.spck_div = spck_div;

    err = g_spi0.p_api->open(g_spi0.p_ctrl, &g_sd_spi_cfg);
    if (FSP_SUCCESS == err)
    {
        g_spi_opened = true;
        g_sd_high_speed_enabled = (bitrate >= SD_SPI_TRANSFER_BITRATE);
    }

    return err;
}

static sd_spi_result_t sd_spi_wait_transfer(uint32_t timeout_ms)
{
    uint32_t start = HAL_GetTick();

    while (!g_spi_transfer_done)
    {
        if ((HAL_GetTick() - start) >= timeout_ms)
        {
            return SD_SPI_ERR_TIMEOUT;
        }
    }

    g_spi_transfer_done = false;
    return (g_spi_event == SPI_EVENT_TRANSFER_COMPLETE) ? SD_SPI_OK : SD_SPI_ERR_TRANSFER;
}

static sd_spi_result_t sd_spi_write_read(const uint8_t * tx, uint8_t * rx, uint32_t length)
{
    fsp_err_t err;

    g_spi_transfer_done = false;
    g_spi_event = SPI_EVENT_TRANSFER_ABORTED;

    err = g_spi0.p_api->writeRead(g_spi0.p_ctrl, tx, rx, length, SPI_BIT_WIDTH_8_BITS);
    if (FSP_SUCCESS != err)
    {
        return SD_SPI_ERR_TRANSFER;
    }

    return sd_spi_wait_transfer(100U);
}

static sd_spi_result_t sd_spi_xfer_byte(uint8_t tx, uint8_t * rx)
{
    uint8_t tx_buf = tx;
    uint8_t rx_buf = 0xFFU;
    sd_spi_result_t result = sd_spi_write_read(&tx_buf, &rx_buf, 1U);

    if ((result == SD_SPI_OK) && (rx != NULL))
    {
        *rx = rx_buf;
    }

    return result;
}

static sd_spi_result_t sd_spi_clock_idle(uint32_t count)
{
    uint8_t dummy = 0xFFU;

    for (uint32_t i = 0; i < count; i++)
    {
        sd_spi_result_t result = sd_spi_xfer_byte(dummy, NULL);
        if (result != SD_SPI_OK)
        {
            return result;
        }
    }

    return SD_SPI_OK;
}

static sd_spi_result_t sd_spi_wait_ready(uint32_t timeout_ms)
{
    uint32_t start = HAL_GetTick();
    uint8_t  rx = 0U;

    do
    {
        sd_spi_result_t result = sd_spi_xfer_byte(0xFFU, &rx);
        if (result != SD_SPI_OK)
        {
            return result;
        }

        if (rx == 0xFFU)
        {
            return SD_SPI_OK;
        }
    } while ((HAL_GetTick() - start) < timeout_ms);

    return SD_SPI_ERR_TIMEOUT;
}

static sd_spi_result_t sd_spi_get_r1(uint8_t * r1)
{
    uint8_t rx = 0xFFU;

    for (uint32_t i = 0; i < 10U; i++)
    {
        sd_spi_result_t result = sd_spi_xfer_byte(0xFFU, &rx);
        if (result != SD_SPI_OK)
        {
            return result;
        }

        if ((rx & 0x80U) == 0U)
        {
            *r1 = rx;
            return SD_SPI_OK;
        }
    }

    return SD_SPI_ERR_TIMEOUT;
}

static uint32_t sd_spi_arg_to_wire(uint32_t sector)
{
    if (g_sd_info.high_capacity)
    {
        return sector;
    }

    return sector * SD_SPI_BLOCK_SIZE;
}

static sd_spi_result_t sd_spi_send_command(uint8_t cmd, uint32_t arg, uint8_t crc, uint8_t * r1, uint8_t * extra, uint32_t extra_len)
{
    uint8_t frame[6];
    sd_spi_result_t result;

    result = sd_spi_wait_ready(50U);
    if (result != SD_SPI_OK)
    {
        return result;
    }

    frame[0] = (uint8_t) (0x40U | cmd);
    frame[1] = (uint8_t) (arg >> 24);
    frame[2] = (uint8_t) (arg >> 16);
    frame[3] = (uint8_t) (arg >> 8);
    frame[4] = (uint8_t) arg;
    frame[5] = crc;

    for (uint32_t i = 0; i < sizeof(frame); i++)
    {
        result = sd_spi_xfer_byte(frame[i], NULL);
        if (result != SD_SPI_OK)
        {
            return result;
        }
    }

    result = sd_spi_get_r1(r1);
    if (result != SD_SPI_OK)
    {
        return result;
    }

    for (uint32_t i = 0; i < extra_len; i++)
    {
        result = sd_spi_xfer_byte(0xFFU, &extra[i]);
        if (result != SD_SPI_OK)
        {
            return result;
        }
    }

    return SD_SPI_OK;
}

static sd_spi_result_t sd_spi_send_acmd41(uint32_t arg, uint8_t * r1)
{
    sd_spi_result_t result;
    uint8_t r1_tmp = 0xFFU;

    result = sd_spi_send_command(SD_CMD55, 0U, 0x01U, &r1_tmp, NULL, 0U);
    if (result != SD_SPI_OK)
    {
        return result;
    }

    return sd_spi_send_command(SD_ACMD41, arg, 0x01U, r1, NULL, 0U);
}

static sd_spi_result_t sd_spi_receive_data_block(uint8_t * buffer, uint32_t length)
{
    sd_spi_result_t result;
    uint8_t token = 0xFFU;
    uint8_t crc_dummy[2];
    uint32_t start = HAL_GetTick();

    do
    {
        result = sd_spi_xfer_byte(0xFFU, &token);
        if (result != SD_SPI_OK)
        {
            return result;
        }

        if (token == SD_DATA_TOKEN_SINGLE)
        {
            break;
        }
    } while ((HAL_GetTick() - start) < SD_SPI_TOKEN_TIMEOUT_MS);

    if (token != SD_DATA_TOKEN_SINGLE)
    {
        return SD_SPI_ERR_TIMEOUT;
    }

    for (uint32_t i = 0; i < length; i++)
    {
        result = sd_spi_xfer_byte(0xFFU, &buffer[i]);
        if (result != SD_SPI_OK)
        {
            return result;
        }
    }

    return sd_spi_write_read((uint8_t[2]) {0xFFU, 0xFFU}, crc_dummy, 2U);
}

static void sd_spi_parse_csd(const uint8_t * csd)
{
    uint8_t csd_structure = (uint8_t) ((csd[0] >> 6) & 0x03U);

    if (csd_structure == 1U)
    {
        uint32_t c_size = ((uint32_t) (csd[7] & 0x3FU) << 16) |
                          ((uint32_t) csd[8] << 8) |
                          ((uint32_t) csd[9]);

        g_sd_info.sector_count = (c_size + 1U) * 1024U;
        g_sd_info.erase_sector_count = 128U;
    }
    else
    {
        uint32_t c_size = ((uint32_t) (csd[6] & 0x03U) << 10) |
                          ((uint32_t) csd[7] << 2) |
                          ((uint32_t) ((csd[8] >> 6) & 0x03U));
        uint32_t c_size_mult = ((uint32_t) (csd[9] & 0x03U) << 1) |
                               ((uint32_t) ((csd[10] >> 7) & 0x01U));
        uint32_t read_bl_len = (uint32_t) (csd[5] & 0x0FU);
        uint32_t block_len = 1UL << read_bl_len;
        uint32_t mult = 1UL << (c_size_mult + 2U);
        uint32_t blocknr = (c_size + 1U) * mult;

        g_sd_info.sector_count = (blocknr * block_len) / SD_SPI_BLOCK_SIZE;
        g_sd_info.erase_sector_count = 1U;
    }
}

static sd_spi_result_t sd_spi_read_csd(void)
{
    uint8_t csd[16];
    uint8_t r1 = 0xFFU;
    sd_spi_result_t result;

    sd_spi_cs_low();
    result = sd_spi_send_command(SD_CMD9, 0U, 0x01U, &r1, NULL, 0U);
    if ((result != SD_SPI_OK) || (r1 != 0x00U))
    {
        sd_spi_cs_high();
        (void) sd_spi_xfer_byte(0xFFU, NULL);
        return (result == SD_SPI_OK) ? SD_SPI_ERR_RESPONSE : result;
    }

    result = sd_spi_receive_data_block(csd, sizeof(csd));
    sd_spi_cs_high();
    (void) sd_spi_xfer_byte(0xFFU, NULL);
    if (result != SD_SPI_OK)
    {
        return result;
    }

    sd_spi_parse_csd(csd);
    return SD_SPI_OK;
}

static void sd_spi_handle_io_failure(void)
{
    sd_spi_mark_not_ready();
}

void spi0_callback(spi_callback_args_t * p_args)
{
    if (p_args == NULL)
    {
        return;
    }

    g_spi_event = p_args->event;
    g_spi_transfer_done = true;
}

sd_spi_result_t SD_SPI_Init(void)
{
    fsp_err_t err;
    sd_spi_result_t result;
    uint8_t r1 = 0xFFU;
    uint8_t r7[4] = {0};
    uint8_t ocr[4] = {0};
    uint32_t start = 0U;
    bool preserved_initialized = g_sd_info.initialized;
    bool preserved_high_capacity = g_sd_info.high_capacity;
    uint8_t preserved_card_type = g_sd_info.card_type;
    uint8_t preserved_ocr[4];
    uint32_t preserved_sector_count = g_sd_info.sector_count;
    uint32_t preserved_erase_sector_count = g_sd_info.erase_sector_count;

    memcpy(preserved_ocr, g_sd_info.ocr, sizeof(preserved_ocr));

    if (FSP_SUCCESS != sd_spi_prepare_io())
    {
        return SD_SPI_ERR_OPEN;
    }

    if (!SD_SPI_IsCardInserted())
    {
        sd_spi_mark_not_ready();
        return SD_SPI_ERR_RESPONSE;
    }

    sd_spi_mark_not_ready();

    err = sd_spi_apply_bitrate(SD_SPI_INIT_BITRATE);
    if (FSP_SUCCESS != err)
    {
        sd_spi_restore_info(preserved_initialized,
                            preserved_high_capacity,
                            preserved_card_type,
                            preserved_ocr,
                            preserved_sector_count,
                            preserved_erase_sector_count);
        return SD_SPI_ERR_OPEN;
    }

    sd_spi_cs_high();
    HAL_Delay(2U);

    result = sd_spi_clock_idle(10U);
    if (result != SD_SPI_OK)
    {
        sd_spi_restore_info(preserved_initialized,
                            preserved_high_capacity,
                            preserved_card_type,
                            preserved_ocr,
                            preserved_sector_count,
                            preserved_erase_sector_count);
        return result;
    }

    sd_spi_cs_low();
    result = sd_spi_send_command(SD_CMD0, 0U, 0x95U, &r1, NULL, 0U);
    sd_spi_cs_high();
    (void) sd_spi_xfer_byte(0xFFU, NULL);
    if ((result != SD_SPI_OK) || (r1 != SD_R1_IDLE_STATE))
    {
        sd_spi_restore_info(preserved_initialized,
                            preserved_high_capacity,
                            preserved_card_type,
                            preserved_ocr,
                            preserved_sector_count,
                            preserved_erase_sector_count);
        return (result == SD_SPI_OK) ? SD_SPI_ERR_RESPONSE : result;
    }

    sd_spi_cs_low();
    result = sd_spi_send_command(SD_CMD8, 0x000001AAU, 0x87U, &r1, r7, 4U);
    sd_spi_cs_high();
    (void) sd_spi_xfer_byte(0xFFU, NULL);
    if (result != SD_SPI_OK)
    {
        sd_spi_restore_info(preserved_initialized,
                            preserved_high_capacity,
                            preserved_card_type,
                            preserved_ocr,
                            preserved_sector_count,
                            preserved_erase_sector_count);
        return result;
    }

    if (r1 == SD_R1_IDLE_STATE)
    {
        if ((r7[2] != 0x01U) || (r7[3] != 0xAAU))
        {
            sd_spi_restore_info(preserved_initialized,
                                preserved_high_capacity,
                                preserved_card_type,
                                preserved_ocr,
                                preserved_sector_count,
                                preserved_erase_sector_count);
            return SD_SPI_ERR_UNSUPPORTED;
        }

        start = HAL_GetTick();
        do
        {
            sd_spi_cs_low();
            result = sd_spi_send_acmd41(0x40000000U, &r1);
            sd_spi_cs_high();
            (void) sd_spi_xfer_byte(0xFFU, NULL);
            if (result != SD_SPI_OK)
            {
                sd_spi_restore_info(preserved_initialized,
                                    preserved_high_capacity,
                                    preserved_card_type,
                                    preserved_ocr,
                                    preserved_sector_count,
                                    preserved_erase_sector_count);
                return result;
            }
            if (r1 == 0x00U)
            {
                break;
            }
        } while ((HAL_GetTick() - start) < SD_SPI_INIT_TIMEOUT_MS);

        if (r1 != 0x00U)
        {
            sd_spi_restore_info(preserved_initialized,
                                preserved_high_capacity,
                                preserved_card_type,
                                preserved_ocr,
                                preserved_sector_count,
                                preserved_erase_sector_count);
            return SD_SPI_ERR_TIMEOUT;
        }

        sd_spi_cs_low();
        result = sd_spi_send_command(SD_CMD58, 0U, 0x01U, &r1, ocr, 4U);
        sd_spi_cs_high();
        (void) sd_spi_xfer_byte(0xFFU, NULL);
        if ((result != SD_SPI_OK) || (r1 != 0x00U))
        {
            sd_spi_restore_info(preserved_initialized,
                                preserved_high_capacity,
                                preserved_card_type,
                                preserved_ocr,
                                preserved_sector_count,
                                preserved_erase_sector_count);
            return (result == SD_SPI_OK) ? SD_SPI_ERR_RESPONSE : result;
        }

        memcpy(g_sd_info.ocr, ocr, sizeof(ocr));
        g_sd_info.high_capacity = ((ocr[0] & 0x40U) != 0U);
        g_sd_info.card_type = g_sd_info.high_capacity ? SD_SPI_CARD_SDHC : SD_SPI_CARD_SDSC_V2;
    }
    else if ((r1 & 0x04U) != 0U)
    {
        start = HAL_GetTick();
        do
        {
            sd_spi_cs_low();
            result = sd_spi_send_acmd41(0U, &r1);
            sd_spi_cs_high();
            (void) sd_spi_xfer_byte(0xFFU, NULL);
            if (result != SD_SPI_OK)
            {
                sd_spi_restore_info(preserved_initialized,
                                    preserved_high_capacity,
                                    preserved_card_type,
                                    preserved_ocr,
                                    preserved_sector_count,
                                    preserved_erase_sector_count);
                return result;
            }
            if (r1 == 0x00U)
            {
                break;
            }
        } while ((HAL_GetTick() - start) < SD_SPI_INIT_TIMEOUT_MS);

        if (r1 != 0x00U)
        {
            sd_spi_restore_info(preserved_initialized,
                                preserved_high_capacity,
                                preserved_card_type,
                                preserved_ocr,
                                preserved_sector_count,
                                preserved_erase_sector_count);
            return SD_SPI_ERR_TIMEOUT;
        }

        g_sd_info.high_capacity = false;
        g_sd_info.card_type = SD_SPI_CARD_SDSC_V1;
    }
    else
    {
        sd_spi_restore_info(preserved_initialized,
                            preserved_high_capacity,
                            preserved_card_type,
                            preserved_ocr,
                            preserved_sector_count,
                            preserved_erase_sector_count);
        return SD_SPI_ERR_UNSUPPORTED;
    }

    if (!g_sd_info.high_capacity)
    {
        sd_spi_cs_low();
        result = sd_spi_send_command(SD_CMD16, SD_SPI_BLOCK_SIZE, 0x01U, &r1, NULL, 0U);
        sd_spi_cs_high();
        (void) sd_spi_xfer_byte(0xFFU, NULL);
        if ((result != SD_SPI_OK) || (r1 != 0x00U))
        {
            sd_spi_restore_info(preserved_initialized,
                                preserved_high_capacity,
                                preserved_card_type,
                                preserved_ocr,
                                preserved_sector_count,
                                preserved_erase_sector_count);
            return (result == SD_SPI_OK) ? SD_SPI_ERR_RESPONSE : result;
        }
    }

    result = sd_spi_read_csd();
    if (result != SD_SPI_OK)
    {
        sd_spi_restore_info(preserved_initialized,
                            preserved_high_capacity,
                            preserved_card_type,
                            preserved_ocr,
                            preserved_sector_count,
                            preserved_erase_sector_count);
        return result;
    }

    err = sd_spi_apply_bitrate(SD_SPI_TRANSFER_BITRATE);
    if (FSP_SUCCESS != err)
    {
        sd_spi_mark_not_ready();
        return SD_SPI_ERR_OPEN;
    }

    g_sd_info.initialized = true;
    return SD_SPI_OK;
}

sd_spi_result_t SD_SPI_ReadBlock(uint32_t sector, uint8_t * buffer)
{
    sd_spi_result_t result;
    uint8_t r1 = 0xFFU;

    if ((buffer == NULL) || !g_sd_info.initialized || !SD_SPI_IsCardInserted())
    {
        sd_spi_mark_not_ready();
        return SD_SPI_ERR_PARAM;
    }

    sd_spi_cs_low();
    result = sd_spi_send_command(SD_CMD17, sd_spi_arg_to_wire(sector), 0x01U, &r1, NULL, 0U);
    if ((result != SD_SPI_OK) || (r1 != 0x00U))
    {
        sd_spi_cs_high();
        (void) sd_spi_xfer_byte(0xFFU, NULL);
        sd_spi_handle_io_failure();
        return (result == SD_SPI_OK) ? SD_SPI_ERR_RESPONSE : result;
    }

    result = sd_spi_receive_data_block(buffer, SD_SPI_BLOCK_SIZE);
    sd_spi_cs_high();
    (void) sd_spi_xfer_byte(0xFFU, NULL);
    if (result != SD_SPI_OK)
    {
        sd_spi_handle_io_failure();
    }

    return result;
}

sd_spi_result_t SD_SPI_WriteBlock(uint32_t sector, const uint8_t * buffer)
{
    sd_spi_result_t result;
    uint8_t r1 = 0xFFU;
    uint8_t resp = 0xFFU;

    if ((buffer == NULL) || !g_sd_info.initialized || !SD_SPI_IsCardInserted())
    {
        sd_spi_mark_not_ready();
        return SD_SPI_ERR_PARAM;
    }

    sd_spi_cs_low();
    result = sd_spi_send_command(SD_CMD24, sd_spi_arg_to_wire(sector), 0x01U, &r1, NULL, 0U);
    if ((result != SD_SPI_OK) || (r1 != 0x00U))
    {
        sd_spi_cs_high();
        (void) sd_spi_xfer_byte(0xFFU, NULL);
        sd_spi_handle_io_failure();
        return (result == SD_SPI_OK) ? SD_SPI_ERR_RESPONSE : result;
    }

    result = sd_spi_xfer_byte(0xFFU, NULL);
    if (result == SD_SPI_OK)
    {
        result = sd_spi_xfer_byte(SD_DATA_TOKEN_SINGLE, NULL);
    }
    if (result != SD_SPI_OK)
    {
        sd_spi_cs_high();
        (void) sd_spi_xfer_byte(0xFFU, NULL);
        sd_spi_handle_io_failure();
        return result;
    }

    for (uint32_t i = 0; i < SD_SPI_BLOCK_SIZE; i++)
    {
        result = sd_spi_xfer_byte(buffer[i], NULL);
        if (result != SD_SPI_OK)
        {
            sd_spi_cs_high();
            (void) sd_spi_xfer_byte(0xFFU, NULL);
            sd_spi_handle_io_failure();
            return result;
        }
    }

    result = sd_spi_xfer_byte(0xFFU, NULL);
    if (result == SD_SPI_OK)
    {
        result = sd_spi_xfer_byte(0xFFU, NULL);
    }
    if (result != SD_SPI_OK)
    {
        sd_spi_cs_high();
        (void) sd_spi_xfer_byte(0xFFU, NULL);
        sd_spi_handle_io_failure();
        return result;
    }

    result = sd_spi_xfer_byte(0xFFU, &resp);
    if (result != SD_SPI_OK)
    {
        sd_spi_cs_high();
        (void) sd_spi_xfer_byte(0xFFU, NULL);
        sd_spi_handle_io_failure();
        return result;
    }

    if ((resp & SD_DATA_RESP_MASK) != SD_DATA_RESP_ACCEPTED)
    {
        sd_spi_cs_high();
        (void) sd_spi_xfer_byte(0xFFU, NULL);
        sd_spi_handle_io_failure();
        return SD_SPI_ERR_RESPONSE;
    }

    result = sd_spi_wait_ready(SD_SPI_BUSY_TIMEOUT_MS);
    sd_spi_cs_high();
    (void) sd_spi_xfer_byte(0xFFU, NULL);
    if (result != SD_SPI_OK)
    {
        sd_spi_handle_io_failure();
    }

    return result;
}

sd_spi_result_t SD_SPI_ReadSectors(uint32_t sector, uint8_t * buffer, uint32_t count)
{
    if ((buffer == NULL) || (count == 0U))
    {
        return SD_SPI_ERR_PARAM;
    }

    for (uint32_t i = 0; i < count; i++)
    {
        sd_spi_result_t result = SD_SPI_ReadBlock(sector + i, &buffer[i * SD_SPI_BLOCK_SIZE]);
        if (result != SD_SPI_OK)
        {
            return result;
        }
    }

    return SD_SPI_OK;
}

sd_spi_result_t SD_SPI_WriteSectors(uint32_t sector, const uint8_t * buffer, uint32_t count)
{
    if ((buffer == NULL) || (count == 0U))
    {
        return SD_SPI_ERR_PARAM;
    }

    for (uint32_t i = 0; i < count; i++)
    {
        sd_spi_result_t result = SD_SPI_WriteBlock(sector + i, &buffer[i * SD_SPI_BLOCK_SIZE]);
        if (result != SD_SPI_OK)
        {
            return result;
        }
    }

    return SD_SPI_OK;
}

sd_spi_result_t SD_SPI_Test(uint32_t sector)
{
    sd_spi_result_t result;

    result = SD_SPI_Init();
    if (result != SD_SPI_OK)
    {
        return result;
    }

    result = SD_SPI_ReadBlock(sector, g_sd_test_bak_buf);
    if (result != SD_SPI_OK)
    {
        return result;
    }

    for (uint32_t i = 0; i < SD_SPI_BLOCK_SIZE; i++)
    {
        g_sd_test_tx_buf[i] = (uint8_t) ((i ^ 0x5AU) & 0xFFU);
    }

    result = SD_SPI_WriteBlock(sector, g_sd_test_tx_buf);
    if (result != SD_SPI_OK)
    {
        return result;
    }

    result = SD_SPI_ReadBlock(sector, g_sd_test_rx_buf);
    if (result != SD_SPI_OK)
    {
        (void) SD_SPI_WriteBlock(sector, g_sd_test_bak_buf);
        return result;
    }

    if (memcmp(g_sd_test_tx_buf, g_sd_test_rx_buf, sizeof(g_sd_test_tx_buf)) != 0)
    {
        (void) SD_SPI_WriteBlock(sector, g_sd_test_bak_buf);
        return SD_SPI_ERR_RESPONSE;
    }

    result = SD_SPI_WriteBlock(sector, g_sd_test_bak_buf);
    if (result != SD_SPI_OK)
    {
        return result;
    }

    return SD_SPI_OK;
}

const sd_spi_info_t * SD_SPI_GetInfo(void)
{
    return &g_sd_info;
}

const char * SD_SPI_ResultString(sd_spi_result_t result)
{
    switch (result)
    {
        case SD_SPI_OK:              return "OK";
        case SD_SPI_ERR_PARAM:       return "PARAM";
        case SD_SPI_ERR_OPEN:        return "OPEN";
        case SD_SPI_ERR_TIMEOUT:     return "TIMEOUT";
        case SD_SPI_ERR_RESPONSE:    return "RESPONSE";
        case SD_SPI_ERR_TRANSFER:    return "TRANSFER";
        case SD_SPI_ERR_UNSUPPORTED: return "UNSUPPORTED";
        default:                     return "UNKNOWN";
    }
}

void SD_SPI_RunFatFsExperiment(void)
{
    FRESULT fr = FR_OK;
    UINT bw = 0U;
    UINT br = 0U;

    memset(&g_sd_exp_fs, 0, sizeof(g_sd_exp_fs));
    memset(&g_sd_exp_fil, 0, sizeof(g_sd_exp_fil));
    memset(g_sd_exp_sector_buf, 0, sizeof(g_sd_exp_sector_buf));
    memset(g_sd_exp_file_buf, 0, sizeof(g_sd_exp_file_buf));

    printf("\r\n================ SD SPI / FatFs Experiment ================\r\n");
    printf("[EXP] CD detect disabled. The test assumes the SD card is already inserted.\r\n");

    fr = f_mount(&g_sd_exp_fs, "1:", 1);
    printf("[EXP] Inserted f_mount => %d\r\n", fr);
    if (fr != FR_OK)
    {
        printf("[EXP] Mount failed, experiment aborted.\r\n");
        return;
    }

    if (SD_SPI_Init() == SD_SPI_OK)
    {
        const sd_spi_info_t * p_info = SD_SPI_GetInfo();
        printf("[EXP] SD init ok, card_type=%u sectors=%lu erase=%lu\r\n",
               p_info->card_type,
               (unsigned long) p_info->sector_count,
               (unsigned long) p_info->erase_sector_count);

        if (SD_SPI_ReadBlock(0U, g_sd_exp_sector_buf) == SD_SPI_OK)
        {
            printf("[EXP] Read sector 0 ok: %02X %02X %02X %02X\r\n",
                   g_sd_exp_sector_buf[0], g_sd_exp_sector_buf[1], g_sd_exp_sector_buf[2], g_sd_exp_sector_buf[3]);
        }
        else
        {
            printf("[EXP] Read sector 0 failed.\r\n");
        }
    }
    else
    {
        printf("[EXP] SD init failed after card insertion.\r\n");
        return;
    }

    printf("[EXP] Step 3: continuous file write/read at 8 MHz.\r\n");
    for (uint32_t i = 0; i < SD_SPI_EXP_RW_LOOPS; i++)
    {
        snprintf(g_sd_exp_file_buf, sizeof(g_sd_exp_file_buf), "loop=%lu tick=%lu\r\n",
                 (unsigned long) i,
                 (unsigned long) HAL_GetTick());

        fr = f_open(&g_sd_exp_fil, SD_SPI_EXP_PATH, FA_OPEN_ALWAYS | FA_WRITE | FA_READ);
        if (fr != FR_OK)
        {
            printf("[EXP] Loop %lu f_open(write) failed: %d\r\n", (unsigned long) i, fr);
            break;
        }

        fr = f_lseek(&g_sd_exp_fil, f_size(&g_sd_exp_fil));
        if (fr == FR_OK)
        {
            fr = f_write(&g_sd_exp_fil, g_sd_exp_file_buf, (UINT) strlen(g_sd_exp_file_buf), &bw);
        }
        if (fr == FR_OK)
        {
            fr = f_sync(&g_sd_exp_fil);
        }
        (void) f_close(&g_sd_exp_fil);
        if (fr != FR_OK)
        {
            printf("[EXP] Loop %lu write failed: %d\r\n", (unsigned long) i, fr);
            break;
        }

        memset(g_sd_exp_file_buf, 0, sizeof(g_sd_exp_file_buf));
        fr = f_open(&g_sd_exp_fil, SD_SPI_EXP_PATH, FA_READ | FA_OPEN_EXISTING);
        if (fr != FR_OK)
        {
            printf("[EXP] Loop %lu f_open(read) failed: %d\r\n", (unsigned long) i, fr);
            break;
        }
        fr = f_lseek(&g_sd_exp_fil,
                     (f_size(&g_sd_exp_fil) > sizeof(g_sd_exp_file_buf) - 1U) ?
                     (f_size(&g_sd_exp_fil) - (sizeof(g_sd_exp_file_buf) - 1U)) : 0U);
        if (fr == FR_OK)
        {
            fr = f_read(&g_sd_exp_fil, g_sd_exp_file_buf, sizeof(g_sd_exp_file_buf) - 1U, &br);
        }
        (void) f_close(&g_sd_exp_fil);
        if (fr != FR_OK)
        {
            printf("[EXP] Loop %lu read failed: %d\r\n", (unsigned long) i, fr);
            break;
        }

        g_sd_exp_file_buf[br] = '\0';
        printf("[EXP] Loop %lu ok, bytes_written=%u bytes_read=%u\r\n",
               (unsigned long) i, bw, br);
    }

    printf("[EXP] Step 4 skipped because CD detect is disabled.\r\n");

    fr = f_mount(&g_sd_exp_fs, "1:", 1);
    printf("[EXP] Final f_mount => %d\r\n", fr);
    (void) f_unmount("1:");

    printf("[EXP] Experiment finished.\r\n");
    printf("===========================================================\r\n");
}
