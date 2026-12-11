/**
 ******************************************************************************
 * @file    uf2_disk.c
 * @brief   STKEY UF2 bootloader: virtual FAT16 disk (TinyUSB MSC callbacks)
 *
 * The host sees an 8MB FAT16 volume with two read-only files
 * (INFO_UF2.TXT and INDEX.HTM). Nothing written to the disk is stored:
 * every written sector is passed to the UF2 block handler, which programs
 * UF2 blocks and ignores the rest (directory entries, FAT, other files).
 *
 *   LBA 0         boot sector
 *   LBA 1..64     FAT #1
 *   LBA 65..128   FAT #2
 *   LBA 129..132  root directory (64 entries)
 *   LBA 133..     data, 1 sector per cluster, cluster 2 = INFO_UF2.TXT, 3 = INDEX.HTM
 ******************************************************************************
 */

#include "boot_config.h"
#include "main.h"
#include "tusb.h"
#include "uf2.h"

#include <string.h>

#define SECTOR_SIZE         512U
#define TOTAL_SECTORS       16384U /* 8MB */
#define RESERVED_SECTORS    1U
#define FAT_COUNT           2U
#define FAT_SECTORS         64U
#define ROOT_ENTRIES        64U
#define ROOT_DIR_SECTORS    ((ROOT_ENTRIES * 32U) / SECTOR_SIZE)
#define FAT1_START          RESERVED_SECTORS
#define FAT2_START          (FAT1_START + FAT_SECTORS)
#define ROOT_DIR_START      (FAT1_START + (FAT_COUNT * FAT_SECTORS))
#define DATA_START          (ROOT_DIR_START + ROOT_DIR_SECTORS)
#define CLUSTER_COUNT       (TOTAL_SECTORS - DATA_START)

#define CLUSTER_INFO        2U
#define CLUSTER_INDEX       3U

/* FAT16 needs 4085 .. 65524 clusters; the FAT must hold an entry for each. */
_Static_assert((CLUSTER_COUNT >= 4085U) && (CLUSTER_COUNT <= 65524U), "not a FAT16 volume");
_Static_assert(((CLUSTER_COUNT + 2U) * 2U) <= (FAT_SECTORS * SECTOR_SIZE), "FAT too small");
_Static_assert(sizeof(BOOT_UF2_VOLUME_LABEL) <= 12U, "volume label longer than 11 characters");

static char const info_txt[] = "UF2 Bootloader 1.00\r\n"
                               "Model: STKEY\r\n"
                               "Board-ID: STM32G474CE-STKEY\r\n"
                               "Date: " __DATE__ "\r\n";

static char const index_htm[] = "<!doctype html><html><head><meta charset=\"utf-8\"><title>STKEY</title></head><body>"
                                "<h3>STKEY UF2 bootloader</h3>"
                                "<p>Copy a STKEY .uf2 file to this drive to update the firmware.</p>"
                                "</body></html>\r\n";

_Static_assert(sizeof(info_txt) <= SECTOR_SIZE, "INFO_UF2.TXT must fit in one cluster");
_Static_assert(sizeof(index_htm) <= SECTOR_SIZE, "INDEX.HTM must fit in one cluster");

static void put_u16(uint8_t* buf, uint32_t offset, uint16_t value)
{
    buf[offset + 0U] = (uint8_t) value;
    buf[offset + 1U] = (uint8_t) (value >> 8);
}

static void put_u32(uint8_t* buf, uint32_t offset, uint32_t value)
{
    put_u16(buf, offset, (uint16_t) value);
    put_u16(buf, offset + 2U, (uint16_t) (value >> 16));
}

static void put_padded(uint8_t* dst, uint32_t len, char const* src)
{
    uint32_t i = 0U;
    for (; (i < len) && (src[i] != '\0'); i++)
    {
        dst[i] = (uint8_t) src[i];
    }
    for (; i < len; i++)
    {
        dst[i] = ' ';
    }
}

static void put_dir_entry(uint8_t* dir, uint32_t index, char const* name, char const* ext, uint8_t attr, uint16_t cluster, uint32_t size)
{
    uint8_t* const entry = &dir[index * 32U];
    put_padded(&entry[0], 8U, name);
    put_padded(&entry[8], 3U, ext);
    entry[11] = attr;
    put_u16(entry, 26U, cluster);
    put_u32(entry, 28U, size);
}

static void read_boot_sector(uint8_t* buf)
{
    buf[0] = 0xEB; /* jump instruction */
    buf[1] = 0x3C;
    buf[2] = 0x90;
    memcpy(&buf[3], "MSDOS5.0", 8);
    put_u16(buf, 11U, SECTOR_SIZE);
    buf[13] = 1U; /* sectors per cluster */
    put_u16(buf, 14U, RESERVED_SECTORS);
    buf[16] = FAT_COUNT;
    put_u16(buf, 17U, ROOT_ENTRIES);
    put_u16(buf, 19U, TOTAL_SECTORS);
    buf[21] = 0xF8; /* fixed disk */
    put_u16(buf, 22U, FAT_SECTORS);
    put_u16(buf, 24U, 63U);  /* sectors per track */
    put_u16(buf, 26U, 255U); /* heads */
    buf[36] = 0x80;          /* drive number */
    buf[38] = 0x29;          /* extended boot signature */
    put_u32(buf, 39U, 0x53544B42UL); /* volume serial */
    put_padded(&buf[43], 11U, BOOT_UF2_VOLUME_LABEL);
    memcpy(&buf[54], "FAT16   ", 8);
    buf[510] = 0x55;
    buf[511] = 0xAA;
}

static void read_fat_sector(uint32_t index, uint8_t* buf)
{
    if (index != 0U)
    {
        return; /* all other clusters are free */
    }
    put_u16(buf, 0U, 0xFFF8U);                /* media descriptor */
    put_u16(buf, 2U, 0xFFFFU);                /* reserved */
    put_u16(buf, CLUSTER_INFO * 2U, 0xFFFFU); /* end of chain */
    put_u16(buf, CLUSTER_INDEX * 2U, 0xFFFFU);
}

static void read_root_dir(uint32_t index, uint8_t* buf)
{
    if (index != 0U)
    {
        return;
    }
    put_padded(&buf[0], 11U, BOOT_UF2_VOLUME_LABEL); /* volume label: 11 characters over name + extension */
    buf[11] = 0x08U;
    put_dir_entry(buf, 1U, "INFO_UF2", "TXT", 0x21U, CLUSTER_INFO, sizeof(info_txt) - 1U);
    put_dir_entry(buf, 2U, "INDEX", "HTM", 0x21U, CLUSTER_INDEX, sizeof(index_htm) - 1U);
}

static void read_sector(uint32_t lba, uint8_t* buf)
{
    memset(buf, 0, SECTOR_SIZE);

    if (lba == 0U)
    {
        read_boot_sector(buf);
    }
    else if (lba < FAT2_START)
    {
        read_fat_sector(lba - FAT1_START, buf);
    }
    else if (lba < ROOT_DIR_START)
    {
        read_fat_sector(lba - FAT2_START, buf);
    }
    else if (lba < DATA_START)
    {
        read_root_dir(lba - ROOT_DIR_START, buf);
    }
    else
    {
        uint32_t const cluster = (lba - DATA_START) + 2U;
        if (cluster == CLUSTER_INFO)
        {
            memcpy(buf, info_txt, sizeof(info_txt) - 1U);
        }
        else if (cluster == CLUSTER_INDEX)
        {
            memcpy(buf, index_htm, sizeof(index_htm) - 1U);
        }
    }
}

/*--------------------------------------------------------------------
 * TinyUSB MSC callbacks
 *--------------------------------------------------------------------*/
void tud_msc_inquiry_cb(uint8_t lun, uint8_t vendor_id[8], uint8_t product_id[16], uint8_t product_rev[4])
{
    (void) lun;
    memcpy(vendor_id, "STKEY   ", 8);
    memcpy(product_id, "UF2 Bootloader  ", 16);
    memcpy(product_rev, "1.00", 4);
}

bool tud_msc_test_unit_ready_cb(uint8_t lun)
{
    (void) lun;
    return true;
}

void tud_msc_capacity_cb(uint8_t lun, uint32_t* block_count, uint16_t* block_size)
{
    (void) lun;
    *block_count = TOTAL_SECTORS;
    *block_size  = SECTOR_SIZE;
}

bool tud_msc_start_stop_cb(uint8_t lun, uint8_t power_condition, bool start, bool load_eject)
{
    (void) lun;
    (void) power_condition;
    (void) start;
    (void) load_eject;
    return true;
}

bool tud_msc_is_writable_cb(uint8_t lun)
{
    (void) lun;
    return true;
}

int32_t tud_msc_read10_cb(uint8_t lun, uint32_t lba, uint32_t offset, void* buffer, uint32_t bufsize)
{
    (void) lun;
    static uint8_t sector[SECTOR_SIZE];
    uint8_t* const dst = (uint8_t*) buffer;
    uint32_t done      = 0U;

    while (done < bufsize)
    {
        if (lba >= TOTAL_SECTORS)
        {
            return -1;
        }

        read_sector(lba, sector);

        uint32_t chunk = SECTOR_SIZE - offset;
        if (chunk > (bufsize - done))
        {
            chunk = bufsize - done;
        }
        memcpy(&dst[done], &sector[offset], chunk);

        done += chunk;
        offset = 0U;
        lba++;
    }
    return (int32_t) bufsize;
}

int32_t tud_msc_write10_cb(uint8_t lun, uint32_t lba, uint32_t offset, uint8_t* buffer, uint32_t bufsize)
{
    (void) lun;
    (void) lba;

    /* With CFG_TUD_MSC_EP_BUFSIZE = 512 every call is whole sectors. */
    if (offset == 0U)
    {
        for (uint32_t pos = 0U; (pos + SECTOR_SIZE) <= bufsize; pos += SECTOR_SIZE)
        {
            Boot_NoteUf2Result(Uf2_WriteSector(&buffer[pos]));
        }
    }
    return (int32_t) bufsize;
}

int32_t tud_msc_scsi_cb(uint8_t lun, uint8_t const scsi_cmd[16], void* buffer, uint16_t bufsize)
{
    (void) scsi_cmd;
    (void) buffer;
    (void) bufsize;

    (void) tud_msc_set_sense(lun, SCSI_SENSE_ILLEGAL_REQUEST, 0x20, 0x00);
    return -1;
}
