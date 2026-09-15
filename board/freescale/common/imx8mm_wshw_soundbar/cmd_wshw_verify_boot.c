// SPDX-License-Identifier: GPL-2.0+

#include <command.h>
#include <common.h>
#include <memalign.h>
#include <wshw_soundbar.h>

#define IMAGE_BUFSIZ     3 * 1024 * 1024

DECLARE_GLOBAL_DATA_PTR;

enum command_ret_t do_wshw_verify_boot(struct cmd_tbl_s *command_table,
					int flag,
					int argc,
					char *const argv[])
{
	ALLOC_CACHE_ALIGN_BUFFER(char, buf, IMAGE_BUFSIZ);

	// Probe SPI and unlock all of it.
	if (wshw_soundbar_unlock())
		return CMD_RET_FAILURE;

	// Initialize images info.
	struct stage3_info main_image;
	struct stage3_info upgrade_image;

	invalidate_image(&main_image);
	invalidate_image(&upgrade_image);

	wshw_soundbar_upgrade(&main_image, &upgrade_image, buf, IMAGE_BUFSIZ);

	wshw_soundbar_verify_images(&main_image, &upgrade_image, buf, IMAGE_BUFSIZ);

	if (!is_image_valid(&main_image)) {
		printf("Valid stage 3 image was not found.\n");
		return CMD_RET_FAILURE;
	}

	printf("(cl/");
	wshw_soundbar_print_cl(main_image.cl);
	printf(")\n");

	// Lock spi before jumping to main stage3 bootloader.
	if (wshw_soundbar_lock())
		return CMD_RET_FAILURE;

	// Transfer control to u-boot 3.5.
	if (wshw_jump_to_main(buf))
		return CMD_RET_FAILURE;

	return CMD_RET_SUCCESS;
}

U_BOOT_CMD(
	wshw_verify_boot,	1,	0,	do_wshw_verify_boot,
	"Verifies all software images to be loaded during the boot process, \n"
	"performs recovery and upgrade if needed, then transfers control to main bootloader",
	""
);
