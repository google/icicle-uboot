/* Based from viking verified boot spl*verify.c */

#include <common.h>
#include <image.h>
#include <linux/libfdt.h>
#include <spi_flash.h>
#include <u-boot/sha256.h>
#include <wshw_soundbar.h>

// At a minimum, wshw os bootloader FIT images should have
// metadata, u-boot, device tree.
// arm trusted fw is also necessary for the stage 3.0 bootloader
// And wshw os kernel FIT images should have
// metadata, kernel, device tree.
// (go/imx8-soundbar-boot-flow)
static const int MIN_IMAGE_COUNT = 3;
static const int MIN_CONF_COUNT = 1;

static int check_hash_node(uint32_t spi_base, uint32_t spi_size,
			   const void *data, int data_len,
			   const void *fit_p, int hash_noffset,
			   uint8_t *data_p, size_t data_buffer_size)
{
	uint8_t digest[SHA256_SUM_LEN];
	char *algo;
	uint8_t *fit_value;
	int fit_value_len;

	if (fit_image_hash_get_algo(fit_p, hash_noffset, &algo)) {
		printf("Can't get hash algo property\n");
		return -1;
	}

	if (strcmp(algo, "sha256")) {
		printf("Only sha256 is supported\n");
		return -1;
	}

	if (fit_image_hash_get_value(fit_p, hash_noffset,
		&fit_value, &fit_value_len)) {
		printf("Can't get hash value property\n");
		return -1;
	}

	if (fit_value_len != SHA256_SUM_LEN) {
		printf("Hash length mismatch\n");
		return -1;
	}

	if (data != NULL) {
		calculate_hash(data, data_len, algo, digest, &fit_value_len);
	} else {
		/* Read data from SPI flash device */
		printf("hashing %lu bytes at SPI 0x%lx using %s\n",
			(ulong)spi_size, (ulong)spi_base, algo);

		sha256_context ctx;
		sha256_starts(&ctx);

		for(uint32_t n = 0; n < spi_size; n += data_buffer_size) {
			uint32_t block = spi_size - n;
			if (block > data_buffer_size) { block = data_buffer_size; }

			if (wshw_spi_flash_read_dm(spi_base + n, block, data_p)) {
				printf("SPI read failed\n");
				return -1;
			}
			sha256_update(&ctx, data_p, block);
		}
		sha256_finish(&ctx, digest);
	}

	if (memcmp(digest, fit_value, SHA256_SUM_LEN)) {
		printf("Hash value mismatch\n");
		return -1;
	}

	return 0;
}

static void verify_image(uint32_t spi_offset, struct stage3_info *image,
			 char *buffer_p, size_t buffer_size)
{
	image->cl = 0;
	image->size = 0;

	// Use the first half of the buffer for the FIT header; the other half
	// for image data.

	void* fit_p = buffer_p;
	size_t fit_buffer_size = buffer_size /2;

	void* data_p = buffer_p + fit_buffer_size;
	size_t data_buffer_size = buffer_size - fit_buffer_size;

	printf("Reading first %lu bytes of possible FIT at SPI address 0x%08lx to get the header.\n",
		sizeof(struct image_header), (ulong)spi_offset);
	if (wshw_spi_flash_read_dm(spi_offset, sizeof(struct image_header), fit_p)) {
		printf("Failed to read image header\n");
		return;
	}

	uint32_t magic = image_get_magic((struct image_header *)fit_p);
	if (magic != FDT_MAGIC) {
		// It's normal to encounter badmagics when looking for an upgrade
		// image -- there usually isn't one there. So don't spam the logs.
		printf("Magic at 0x%08lX (0x%08lx) is not FDT\n", (ulong)fit_p, (ulong)magic);
		return;
	}

	ulong fit_size = fdt_totalsize(fit_p);
	printf("fit_size = %lu\n", fit_size);
	if (fit_size < sizeof(struct image_header) ||
		fit_size > fit_buffer_size) {
		printf("FIT size is invalid\n");
		return;
	}

	if (wshw_spi_flash_read_dm(spi_offset, fit_size, fit_p)) {
		printf("Failed to read image\n");
		return;
	}

	if (!fit_check_format(fit_p)) {
		printf("FIT format check failed\n");
		return;
	}
	printf("FIT format valid.\n");

	// Get the root node for images
	int images_noffset = fdt_path_offset(fit_p, FIT_IMAGES_PATH);
	if (images_noffset < 0 || images_noffset >= fit_size) {
		printf("Invalid images_noffset\n");
		return;
	}
	printf("images_noffset=%d\n", images_noffset);

	int header_size = (fit_size + 3) & ~3;
	int full_size = 0;
	int cl_number = 0;

	// Traverse all image nodes. This serves multiple purposes:
	// - Ensure there are the correct number of images, no more.
	// - Figure out the complete size of the FIT file, including data.
	// - Figure out where the metadata image is.
	int image_noffset = 0;
	int image_count = 0;
	int metadata_image_offset = -1;
	int metadata_image_size = -1;
	bool external_data = false;

	fdt_for_each_subnode(image_noffset, fit_p, images_noffset) {
		image_count++;

		printf("image_noffset=%d\n", image_noffset);
		if (image_noffset < 0 || image_noffset >= fit_buffer_size) {
			printf("invalid image_noffset\n");
			return;
		}
		const char* image_name = fit_get_name(fit_p, image_noffset, NULL);
		printf("image_name=\"%s\"\n", image_name);

		int offset = 0;
		int size = 0;
		size_t length = 0;
		const void *data = NULL;

		if (!fit_image_get_data_position(fit_p, image_noffset, &offset)) {
			external_data = true;
		} else if (!fit_image_get_data_offset(fit_p, image_noffset, &offset)) {
			offset += header_size;
			external_data = true;
		}

		if (external_data) {
			if (fit_image_get_data_size(fit_p, image_noffset, &size)) {
				printf("failed to get image data size\n");
				return;
			}
			printf("offset=%d size=%d\n", offset, size);
			if (offset < 0 || offset > STAGE3_MAX_SIZE) {
				printf("Invalid image data offset\n");
				return;
			}
			if (size < 0 || size > STAGE3_MAX_SIZE) {
				printf("Invalid image data size\n");
				return;
			}
			int end = offset + size;
			if (end > full_size) {
				full_size = end;
			}
		} else {
			/* Embedded data */
			if (fit_image_get_data(fit_p, image_noffset, &data, &length)) {
				printf("Cannot get image data/size\n");
				return;
			}
			offset = 0;
			size = length;
		}

		// Check the hash on all image nodes.
                int found_hash = 0;
                int hash_noffset = 0;;
                fdt_for_each_subnode(hash_noffset, fit_p, image_noffset) {
                        const char* hash_name =
                                fit_get_name(fit_p, hash_noffset, NULL);
                        if (!strncmp(hash_name, FIT_HASH_NODENAME,
                                strlen(FIT_HASH_NODENAME))) {
                                found_hash = 1;
                                if (check_hash_node(spi_offset + offset, size,
							data, length,
                                        		fit_p, hash_noffset,
                                        		data_p, data_buffer_size)) {
                                        printf("%s/%s failed\n",
                                                image_name, hash_name);
                                        return;
                                }
                                break;
                        }
                }
                if (!found_hash) {
                        printf("No hash for image: %s\n", image_name);
                        return;
                }

		if (!strcmp(image_name, "metadata")) {
			metadata_image_offset = offset;
			metadata_image_size = size;
			if (metadata_image_size > buffer_size) {
				printf("Metadata block is too large\n");
				return;
			}
			if (external_data) {
				// Read CL# from the metadata chunk.
				if (wshw_spi_flash_read_dm(
					spi_offset + metadata_image_offset,
					metadata_image_size, buffer_p)) {
					printf("Failed to read metadata image\n");
					return;
				}
				cl_number = wshw_soundbar_metadata_get_build_cl(buffer_p,
										metadata_image_size);
			} else {
				cl_number = wshw_soundbar_metadata_get_build_cl((char*) data,
                                                                                metadata_image_size);
			}
			if (!cl_number) {
				printf("Missing or invalid build_cl in metadata\n");
				return;
			}
		}
	}
	if (image_count < MIN_IMAGE_COUNT) {
		printf("Wrong image count. Need at least %d.\n", MIN_IMAGE_COUNT);
		return;
	}
	if (metadata_image_offset < 0 || metadata_image_size <= 0) {
		printf("Couldn't find metadata image\n");
		return;
	}

	// This is the total size of the FIT file, including external data.
	// For FIT with embedded data, this may be the sum of the sizes of all images.
	if (!external_data) full_size = fit_size;
	printf("full_size=%d\n", full_size);
	if (full_size > STAGE3_MAX_SIZE) {
		printf("Invalid image size\n");
		return;
	}

	// Get the root node for configurations
	int confs_noffset = fdt_path_offset(fit_p, FIT_CONFS_PATH);
	if (confs_noffset < 0 || confs_noffset >= fit_size) {
		printf("Invalid confs_noffset\n");
		return;
	}
	printf("confs_noffset=%d\n", confs_noffset);

	// Traverse all configuration nodes.
	// This is where the signature check actually happens.
	int conf_noffset;
	int conf_count = 0;
	fdt_for_each_subnode(conf_noffset, fit_p, confs_noffset) {
		conf_count++;

		if (conf_noffset < 0 || conf_noffset >= fit_buffer_size) {
			printf("Invalid conf_noffset\n");
			return;
		}

		// Make sure we have the signature node before verifying or
		// `fit_config_verify` will just return 0 since there's nothing to verify.
		if (fdt_subnode_offset(gd_fdt_blob(), 0, FIT_SIG_NODENAME) < 0) {
			printf("No signature node found in device tree\n");
			if (wshw_soundbar_is_devmode()) {
				printf("[Warning: Can't verify configuration. "
					"Allowing because dev mode.]\n");
			} else {
				return;
			}
		}

		// Verify signature on this configuration.
		if (fit_config_verify(fit_p, conf_noffset)) {
			printf("Invalid signature on configuration\n");
			if (wshw_soundbar_is_devmode()) {
				printf("[Warning: Signature check failed. "
					"Allowing because dev mode.]\n");
			} else {
				return;
			}
		} else {
			const char* conf_name = fit_get_name(fit_p, conf_noffset, NULL);
			printf("Verified config %s of fit image at offset 0x%08lX in SPI\n",
				conf_name, (ulong)spi_offset);
		}
	}
	if (conf_count < MIN_CONF_COUNT) {
		printf("Wrong configuration count. Need at least %d.\n", MIN_CONF_COUNT);
		return;
	}

	image->cl = cl_number;
	image->size = full_size;
}

void wshw_soundbar_verify_images(struct stage3_info *main_image,
				 struct stage3_info *upgrade_image,
				 void *buffer_p, size_t buffer_size)
{
	if (!is_image_valid(main_image)) {
		verify_image(CONFIG_SYS_SPI_U_BOOT_OFFS, main_image,
				buffer_p, buffer_size);
	}

	if (!is_image_valid(upgrade_image)) {
		verify_image(CONFIG_UPGRADE_STAGE3_OFFS, upgrade_image,
				buffer_p, buffer_size);
	}
}
