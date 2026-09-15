#ifndef _WSHW_SOUNDBAR_H_
#define _WSHW_SOUNDBAR_H_

#include <common.h>
#include <spi_flash.h>

static const uint32_t STAGE3_MAX_SIZE = 0x180000;
static const uint32_t SPI_PROTECT_BLOCK = 0x10000;

typedef unsigned long long cl_t;

/* Info about a stage 3 image */
struct stage3_info {
	/* Build CL#, or zero if invalid */
	cl_t cl;
	/* Size in bytes, or zero if invalid */
	size_t size;
};

static inline int is_image_valid(struct stage3_info *info)
{
	return info->cl > 0 && info->size > 0;
}

static inline void invalidate_image(struct stage3_info *info)
{
	info->cl = 0;
	info->size = 0;
}

/* Validate both stage 3 images in SPI. */
void wshw_soundbar_verify_images(
	struct stage3_info *main_image,
	struct stage3_info *upgrade_image,
	void *buffer_p, size_t buffer_size);

/* Execute soundbar DFU flow */
void wshw_soundbar_upgrade(
	struct stage3_info *main_image,
	struct stage3_info *upgrade_image,
	char *buffer_p, size_t buffer_size);

/**
 * wshw_spi_flash_probe: probes the SPI flash
 *
 * Return:      0 on success, or negative error number
 */
int wshw_spi_flash_probe(void);

/**
 * wshw_soundbar_unlock: probes the SPI flash if not yet active
 *              and does a global block protection unlock (ULBPR)
 *
 * Return:      0 on success, or negative error number
 */
int wshw_soundbar_unlock(void);

/**
 * wshw_soundbar_lock: locks down SPI. Probes the device if not yet active.
 *
 * Return:      0 on success, or negative error number
 */
int wshw_soundbar_lock(void);

/**
 * wshw_spi_flash_read_dm: Wrapper function for `spi_flash_read_dm()`.
 *
 * Return:      0 on success, or negative error number
 */
int wshw_spi_flash_read_dm(u32 offset, size_t len, void *buf);

/**
 * wshw_spi_flash_write_dm: Wrapper function for `spi_flash_write_dm()`.
 *
 * Return:      0 on success, or negative error number
 */
int wshw_spi_flash_write_dm(u32 offset, size_t len, const void *buf);

/**
 * wshw_spi_flash_erase_dm: Wrapper function for `spi_flash_erase_dm()`.
 *
 * Return:      0 on success, or negative error number
 */
int wshw_spi_flash_erase_dm(u32 offset, size_t len);

/**
 * wshw_spi_flash_protect: Wrapper function for `spi_flash_protect()`.
 *
 * Return:      0 on success, or negative error number
 */
int wshw_spi_flash_protect(u32 offset, u32 len, bool prot);

/**
 * wshw_get_mtd_info: Access mtd info structure.
 *
 * Return:      0 on success, or negative error number
 */
int wshw_get_mtd_info(struct mtd_info **mtd_info);

/**
 * wshw_soundbar_metadata_get_build_cl: reads build CL# out of a soundbar metadata block
 *
 * @metadata:   FIT metadata
 * @size:       metadata image size
 * Return:      build CL number
 */
cl_t wshw_soundbar_metadata_get_build_cl(const char *metadata, size_t size);

/* Print the build CL number */
void wshw_soundbar_print_cl(cl_t cl);

/**
 * wshw_jump_to_main():  Transfer control to the main stage3 bootloader
 *			 (from stage3 FIT 3.0 to stage3 FIT 3.5).
 * 			 Load U-boot proper 3.5, DTB and metadata from FIT.
 *
 * @buf:                 Buffer to put the data that is read
 * Return:               0 if OK, -ve on error
 */
int wshw_jump_to_main(void *buf);

/* Return true when in dev mode. */
int wshw_soundbar_is_devmode(void);

enum icicle_build_type_t {
	BUILD_TYPE_DEBUG,
	BUILD_TYPE_DEV,
	BUILD_TYPE_MFG,
	BUILD_TYPE_PROD,
	BUILD_TYPE_RAM,
	BUILD_TYPE_UNKNOWN,
};

enum icicle_build_type_t icicle_build_type(void);

#endif /* _WSHW_SOUNDBAR_H_ */
