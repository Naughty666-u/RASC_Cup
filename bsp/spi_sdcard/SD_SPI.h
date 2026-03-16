#ifndef __SD_SPI_H
#define __SD_SPI_H

#include "hal_data.h"
#include <stdbool.h>
#include <stdint.h>

typedef enum e_sd_spi_result
{
    SD_SPI_OK = 0,
    SD_SPI_ERR_PARAM,
    SD_SPI_ERR_OPEN,
    SD_SPI_ERR_TIMEOUT,
    SD_SPI_ERR_RESPONSE,
    SD_SPI_ERR_TRANSFER,
    SD_SPI_ERR_UNSUPPORTED,
} sd_spi_result_t;

typedef struct st_sd_spi_info
{
    bool     initialized;
    bool     high_capacity;
    uint8_t  card_type;
    uint8_t  ocr[4];
    uint32_t sector_count;
    uint32_t erase_sector_count;
} sd_spi_info_t;

void spi0_callback(spi_callback_args_t * p_args);

sd_spi_result_t SD_SPI_Init(void);
sd_spi_result_t SD_SPI_ReadBlock(uint32_t sector, uint8_t * buffer);
sd_spi_result_t SD_SPI_WriteBlock(uint32_t sector, const uint8_t * buffer);
sd_spi_result_t SD_SPI_ReadSectors(uint32_t sector, uint8_t * buffer, uint32_t count);
sd_spi_result_t SD_SPI_WriteSectors(uint32_t sector, const uint8_t * buffer, uint32_t count);
sd_spi_result_t SD_SPI_Test(uint32_t sector);
const sd_spi_info_t * SD_SPI_GetInfo(void);
bool SD_SPI_IsCardInserted(void);
void SD_SPI_RunFatFsExperiment(void);
const char * SD_SPI_ResultString(sd_spi_result_t result);

#endif
