/* Ported from viking verified boot spl*upgrade.c */

#include <common.h>
#include <spi_flash.h>
#include <wshw_soundbar.h>

void wshw_soundbar_upgrade(struct stage3_info *main_image,
			   struct stage3_info *upgrade_image,
			   char *buffer_p, size_t buffer_size)
{
	// Always force a re-check of the upgrade image whenever this is called.
	invalidate_image(upgrade_image);

	wshw_soundbar_verify_images(main_image, upgrade_image, buffer_p, buffer_size);

	if (!is_image_valid(upgrade_image)) {
		printf("Valid upgrade image not found\n");
		return;
	}

	printf("Found an upgrade bootloader (cl/");
	wshw_soundbar_print_cl(upgrade_image->cl);
	printf(") on SPI.\n");

	if (is_image_valid(main_image) && upgrade_image->cl < main_image->cl) {
		printf("It's older than the main (cl/");
		wshw_soundbar_print_cl(main_image->cl);
		printf("). ");
		if (wshw_soundbar_is_devmode()) {
			printf("Allowing because dev mode.\n");
		} else {
			printf("Skipping.\n");
			return;
		}
	}

	invalidate_image(main_image);

	printf("Copying it to upgradeable stage 3 area...\n");

	struct mtd_info *mtd = NULL;
	if (wshw_get_mtd_info(&mtd)) {
		return;
	}
	ulong erase_block = mtd->erasesize;
	if (erase_block <= 0) {
		printf("Failed to probe SPI erase size, %lu\n", erase_block);
		return;
	}

	// Copy the upgrade stage3 to the actual stage3.
	int full_unprotect_size = upgrade_image->size + SPI_PROTECT_BLOCK - 1;
	full_unprotect_size -= (full_unprotect_size % SPI_PROTECT_BLOCK);
	printf("About to unprotect %d bytes\n", full_unprotect_size);

	if (wshw_spi_flash_protect(CONFIG_SYS_SPI_U_BOOT_OFFS, full_unprotect_size, 0)) {
		printf("SPI unprotect failed\n");
		return;
	}

	int full_erase_size = upgrade_image->size + erase_block - 1;
	full_erase_size -= (full_erase_size % erase_block);
	printf("About to erase %d bytes\n", full_erase_size);

	if (wshw_spi_flash_erase_dm(CONFIG_SYS_SPI_U_BOOT_OFFS, full_erase_size)) {
		printf("SPI erase failed\n");
		return;
	}

	for (int block_offset = 0; block_offset < upgrade_image->size;
			block_offset += buffer_size) {
		int block_size = upgrade_image->size - block_offset;
		if (block_size > buffer_size) { block_size = buffer_size; }

		printf("Copying %d bytes at offset 0x%lx\n", block_size,
			(ulong)block_offset);

		if (wshw_spi_flash_read_dm(CONFIG_UPGRADE_STAGE3_OFFS + block_offset, block_size,
						buffer_p)) {
			printf("SPI read failed\n");
			return;
		}

		if (wshw_spi_flash_write_dm(CONFIG_SYS_SPI_U_BOOT_OFFS + block_offset,
						block_size, buffer_p)) {
			printf("SPI write failed\n");
			return;
		}
	}

	printf("Stage 3 bootloader updated!\n");

	// Erase the first block of the upgrade image to remove the magic for
	// next time.
	if (wshw_spi_flash_protect(CONFIG_UPGRADE_STAGE3_OFFS, SPI_PROTECT_BLOCK, 0)) {
		printf("Failed to unprotect upgrade magic\n");
		printf("This is weird, but not fatal. (The upgrade image will be copied "
			"on every boot. This will slowly wear out the SPI flash!)\n");
		return;
	}

	if (wshw_spi_flash_erase_dm(CONFIG_UPGRADE_STAGE3_OFFS, erase_block)) {
		printf("Failed to erase upgrade magic\n");
		printf("This is weird, but not fatal. (The upgrade image will be copied "
			"on every boot. This will slowly wear out the SPI flash!)\n");
		return;
	}

	printf("Successfully upgraded %ld bytes from 0x%lx -> 0x%lx\n",
		(ulong)upgrade_image->size,
		(ulong)CONFIG_UPGRADE_STAGE3_OFFS,
		(ulong)CONFIG_SYS_SPI_U_BOOT_OFFS);
}
