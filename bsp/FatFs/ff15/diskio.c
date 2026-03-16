/*-----------------------------------------------------------------------*/
/* Low level disk I/O module SKELETON for FatFs     (C)ChaN, 2019        */
/*-----------------------------------------------------------------------*/
/* If a working storage control module is available, it should be        */
/* attached to the FatFs via a glue function rather than modifying it.   */
/* This is an example of glue functions to attach various exsisting      */
/* storage control modules to the FatFs module with a defined API.       */
/*-----------------------------------------------------------------------*/

#include "ff.h"
#include "diskio.h"
#include "SD_SPI.h"

/* Definitions of physical drive number for each drive */
#define DEV_FLASH       0
#define DEV_SDCARD      1

#define SD_SECTOR_SIZE  512U

/*-----------------------------------------------------------------------*/
/* Get Drive Status                                                      */
/*-----------------------------------------------------------------------*/

DSTATUS disk_status (
    BYTE pdrv
)
{
    switch (pdrv)
    {
        case DEV_FLASH:
            return RES_OK;

        case DEV_SDCARD:
        {
            const sd_spi_info_t * p_info = SD_SPI_GetInfo();

            if (!SD_SPI_IsCardInserted())
            {
                return STA_NOINIT | STA_NODISK;
            }

            if ((p_info != NULL) && p_info->initialized)
            {
                return RES_OK;
            }

            return STA_NOINIT;
        }

        default:
            return STA_NOINIT;
    }
}

/*-----------------------------------------------------------------------*/
/* Inidialize a Drive                                                    */
/*-----------------------------------------------------------------------*/

DSTATUS disk_initialize (
    BYTE pdrv
)
{
    switch (pdrv)
    {
        case DEV_FLASH:
            return RES_OK;

        case DEV_SDCARD:
            if (!SD_SPI_IsCardInserted())
            {
                return STA_NOINIT | STA_NODISK;
            }

            return (SD_SPI_Init() == SD_SPI_OK) ? RES_OK : STA_NOINIT;

        default:
            return STA_NOINIT;
    }
}

/*-----------------------------------------------------------------------*/
/* Read Sector(s)                                                        */
/*-----------------------------------------------------------------------*/

DRESULT disk_read (
    BYTE pdrv,
    BYTE * buff,
    LBA_t sector,
    UINT count
)
{
    switch (pdrv)
    {
        case DEV_FLASH:
            return RES_OK;

        case DEV_SDCARD:
            if ((buff == NULL) || (count == 0U))
            {
                return RES_PARERR;
            }

            if (!SD_SPI_IsCardInserted())
            {
                return RES_NOTRDY;
            }

            return (SD_SPI_ReadSectors((uint32_t) sector, buff, (uint32_t) count) == SD_SPI_OK) ? RES_OK : RES_ERROR;

        default:
            return RES_PARERR;
    }
}

/*-----------------------------------------------------------------------*/
/* Write Sector(s)                                                       */
/*-----------------------------------------------------------------------*/

#if FF_FS_READONLY == 0

DRESULT disk_write (
    BYTE pdrv,
    const BYTE * buff,
    LBA_t sector,
    UINT count
)
{
    uint32_t write_addr;

    switch (pdrv)
    {
        case DEV_FLASH:
            write_addr = (uint32_t) sector << 12;
            (void) write_addr;
            return RES_OK;

        case DEV_SDCARD:
            if ((buff == NULL) || (count == 0U))
            {
                return RES_PARERR;
            }

            if (!SD_SPI_IsCardInserted())
            {
                return RES_NOTRDY;
            }

            return (SD_SPI_WriteSectors((uint32_t) sector, buff, (uint32_t) count) == SD_SPI_OK) ? RES_OK : RES_ERROR;

        default:
            return RES_PARERR;
    }
}

#endif

/*-----------------------------------------------------------------------*/
/* Miscellaneous Functions                                               */
/*-----------------------------------------------------------------------*/

DRESULT disk_ioctl (
    BYTE pdrv,
    BYTE cmd,
    void * buff
)
{
    switch (pdrv)
    {
        case DEV_FLASH:
            switch (cmd)
            {
                case GET_SECTOR_COUNT:
                    *(DWORD *) buff = 1024U;
                    return RES_OK;

                case GET_SECTOR_SIZE:
                    *(WORD *) buff = 4096U;
                    return RES_OK;

                case GET_BLOCK_SIZE:
                    *(DWORD *) buff = 1U;
                    return RES_OK;

                case CTRL_SYNC:
                    return RES_OK;

                default:
                    return RES_PARERR;
            }

        case DEV_SDCARD:
        {
            const sd_spi_info_t * p_info = SD_SPI_GetInfo();

            if (!SD_SPI_IsCardInserted())
            {
                return RES_NOTRDY;
            }

            if ((p_info == NULL) || !p_info->initialized)
            {
                return RES_NOTRDY;
            }

            switch (cmd)
            {
                case CTRL_SYNC:
                    return RES_OK;

                case GET_SECTOR_SIZE:
                    *(WORD *) buff = (WORD) SD_SECTOR_SIZE;
                    return RES_OK;

                case GET_BLOCK_SIZE:
                    *(DWORD *) buff = p_info->erase_sector_count;
                    return RES_OK;

                case GET_SECTOR_COUNT:
                    *(DWORD *) buff = p_info->sector_count;
                    return RES_OK;

                default:
                    return RES_PARERR;
            }
        }

        default:
            return RES_PARERR;
    }
}
