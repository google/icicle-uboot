// SPDX-License-Identifier: GPL-2.0+

#include <command.h>
#include <common.h>
#include <mapmem.h>
#include <wshw_soundbar.h>
DECLARE_GLOBAL_DATA_PTR;

// command itself + address
#define CMD_WSHW_SOUNDBAR_VERIFY_MAXARGS 2

enum command_ret_t do_cmd_wshw_soundbar_verify(struct cmd_tbl_s *command_table,
					       int flag,
					       int argc,
					       char *const argv[])
{
	void* blob;
	unsigned long addr;

	if (argc > 1) {
		char* addr_arg = argv[1];

		printf("Received address \"%s\" from command args\n", addr_arg);

		addr = simple_strtoul(addr_arg, NULL, 16);
		blob = map_sysmem(addr, 0);

		printf("Converted it to address %p.\n", blob);

	} else {
		printf("Address argument is required.\n");
		return CMD_RET_USAGE;
	}

	// Quick Sanity
	uint32_t magic = image_get_magic((struct image_header *)blob);
	if (magic != FDT_MAGIC) {
		printf("Magic (0x%08lx) is not FDT\n", (ulong)magic);
		return CMD_RET_FAILURE;
	}

	// Get the root node for configurations
	ulong fit_size = fdt_totalsize(blob);
	int confs_noffset = fdt_path_offset(blob, FIT_CONFS_PATH);
	if (confs_noffset < 0 || confs_noffset >= fit_size) {
		printf("There were was no %s node in the provided FIT image\n",	FIT_CONFS_PATH);
		return CMD_RET_FAILURE;
	}
	debug("confs_noffset=%d\n", confs_noffset);

	// Make sure that we have required signature keys in our global device tree.
	// If there are none, then fit_config_verify() will declare all configurations
	// valid simply because nobody asked it to check signatures.
	int sig_node = fdt_subnode_offset(gd_fdt_blob(), 0, FIT_SIG_NODENAME);
	if (sig_node < 0) {
		printf("%s: No signature node found in global device tree can't verify next "
			"boot stage: %s\n", __func__, fdt_strerror(sig_node));
		if (wshw_soundbar_is_devmode()) {
			printf("But that's OK because dev mode is on.\n");
		} else {
			return CMD_RET_FAILURE;
		}
	}

	// Verify signatures on each configuration in the FIT.
	int configurations = 0;
	int conf_noffset;
	fdt_for_each_subnode(conf_noffset, blob, confs_noffset) {
		configurations++;
		// fit_config_verify() returns 0 when verified.
		if (fit_config_verify(blob, conf_noffset)) {
			printf("Signature verification failed on configuration %s\n",
				fit_get_name(blob, conf_noffset, NULL));
			if (wshw_soundbar_is_devmode()) {
				printf("But that's OK because dev mode is on.\n");
			} else {
				return CMD_RET_FAILURE;
			}
		}
	}

	// We can get here if either:
	// All configurations were valid  \o/
	// --or--
	// There were no configurations at all. X-(
	if (configurations > 0) {
		printf("Verified all %d configurations in the FIT.\n", configurations);
		return CMD_RET_SUCCESS;
	}
	printf("There were no configuration nodes in the FIT to verify. That's "
		"unpossible.");
	return CMD_RET_FAILURE;
}

U_BOOT_CMD(
	wshw_soundbar_verify,	CMD_WSHW_SOUNDBAR_VERIFY_MAXARGS,	0,	do_cmd_wshw_soundbar_verify,
	"verify a signed FIT image",
	"<addr>\n"
	"    - Verify the fit image located at <addr>. For correct scripting,\n"
	"      returns CMD_RET_SUCCESS if the image is valid, CMD_RET_FAILURE\n"
	"      otherwise\n"
);

