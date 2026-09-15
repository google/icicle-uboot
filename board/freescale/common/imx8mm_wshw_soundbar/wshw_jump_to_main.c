// SPDX-License-Identifier: GPL-2.0+

#include <common.h>
#include <image.h>
#include <linux/libfdt.h>
#include <memalign.h>
#include <wshw_soundbar.h>

DECLARE_GLOBAL_DATA_PTR;

static int fit_get_node_for_type(const void *fit, int images_node,
				 int conf_node, const char *type)
{
	int len, node;
	const char *name;

	name = (char*)fdt_getprop(fit, conf_node, type, &len);
	if (!name) {
		printf("%s: Cannot find property '%s': %d\n", __func__, type, len);
		return -EINVAL;
	}

	node = fdt_subnode_offset(fit, images_node, name);
	if (node < 0) {
		printf("%s: Cannot find image node '%s': %d\n", __func__, name, node);
		return -EINVAL;
	}

	return node;
}

static int fit_load_image_with_fdt(const void *fit, int images_node,
				   int conf_node, const char *type)
{
	int node = fit_get_node_for_type(fit, images_node, conf_node, type);
	if (node < 0)
		return node;

	// Get the image load address to copy into.
	ulong load_addr;
	if (fit_image_get_load(fit, node, &load_addr)) {
		return -1;
	}

	const void *data;
	size_t length;
	if (fit_image_get_data_and_size(fit, node, &data, &length)) {
		printf("%s: Cannot get image data/size\n", __func__);
		return -1;
	}

	printf("## %s: '%s', loadaddr=%lx, size=%lx\n",
		type, fit_get_name(fit, node, NULL),
		load_addr, (unsigned long)length);

	memcpy((void *)load_addr, data, length);

	// Append the FDT.
	node = fit_get_node_for_type(fit, images_node, conf_node, FIT_FDT_PROP);
	if (node < 0)
		return node;

	load_addr += length;

	if (fit_image_get_data_and_size(fit, node, &data, &length)) {
		printf("%s: Cannot get FDT data/size\n", __func__);
		return -1;
	}

	printf("## %s: '%s', loadaddr=%lx, size=%lx\n",
		FIT_FDT_PROP, fit_get_name(fit, node, NULL),
		load_addr, (unsigned long)length);

	memcpy((void *)load_addr, data, length);

	return 0;
}

unsigned long do_go_exec(ulong (*entry)(int, char * const []), int argc,
                                 char * const argv[])
{
        return entry(argc, argv);
}

int wshw_jump_to_main(void *buf)
{
        // Read main FIT.
	void *fit = buf;
	if (wshw_spi_flash_read_dm(CONFIG_SYS_SPI_U_BOOT_OFFS,
			      sizeof(struct image_header), fit)) {
		printf("%s: Failed to read image header\n", __func__);
                return -1;
        }

	if (image_get_magic(fit) != FDT_MAGIC) {
		printf("%s: Cannot find FDT header\n", __func__);
                return -1;
	}

	ulong size = fdt_totalsize(fit);

	if (wshw_spi_flash_read_dm(CONFIG_SYS_SPI_U_BOOT_OFFS,
			      size, fit)) {
		printf("%s: Failed to read image\n", __func__);
		return -1;
	}

	int images_node = fdt_path_offset(fit, FIT_IMAGES_PATH);
        if (images_node < 0) {
                printf("%s: Cannot find /images node: %d\n", __func__, images_node);
                return -1;
        }

	int conf_node = fdt_path_offset(fit, FIT_CONFS_PATH);
	if (conf_node < 0) {
		printf("%s: Cannot find /configurations node: %d\n", __func__, conf_node);
                return -1;
        }

	// Find the default configuration node.
	int len;
	const char* conf_name = fdt_getprop(fit, conf_node, "default", &len);
	printf("FIT conf name '%s'\n", conf_name);

	int node;
	char* name;
	fdt_for_each_subnode(node, fit, conf_node) {
		name = (char*)fdt_getprop(fit, node, "description", &len);
		if (!name) {
			printf("Missing description\n");
	                return -1;
		}

		if (conf_name) {
			const char *node_name = fdt_get_name(fit, node, NULL);
			if (strcmp(conf_name, node_name) == 0) {
				conf_node = node;
				break;
			}
		}
	}

	// Find and load the u-boot firmware.
	if (fit_load_image_with_fdt(fit, images_node, conf_node, FIT_FIRMWARE_PROP)) {
		return -1;
	}

	// Find and load the metadata.
	if (fit_load_image_with_fdt(fit, images_node, conf_node, "metadata")) {
		return -1;
	}

	// Get u-boot loadaddress.
	node = fit_get_node_for_type(fit, images_node, conf_node, FIT_FIRMWARE_PROP);
	if (node < 0)
		return node;

	ulong load_addr;
	if (fit_image_get_load(fit, node, &load_addr)) {
		return -1;
	}

	// Jump to main bootloader.
	printf("## Jumping to '%s' at 0x%08lX ...\n", fit_get_name(fit, node, NULL), load_addr);
	do_go_exec((void *)load_addr, 1, NULL);

	return 0;
}
