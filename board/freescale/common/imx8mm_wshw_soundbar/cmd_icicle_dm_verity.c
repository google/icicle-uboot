#include <common.h>
#include <command.h>
#include <wshw_soundbar.h>

enum command_ret_t do_cmd_icicle_dm_verity(
		struct cmd_tbl_s *command_table,
		int flag,
		int argc,
		char* const argv[]) {
	enum icicle_build_type_t build_type = icicle_build_type();
	printf("Icicle build type: %d\n", build_type);
	switch (build_type) {
		case BUILD_TYPE_DEBUG:
		case BUILD_TYPE_MFG:
		case BUILD_TYPE_RAM:
			// DM Verity is always disabled for debug, factory and RAM builds.
			return CMD_RET_FAILURE;
		case BUILD_TYPE_DEV:
			// DM Verity for dev build is enabled based on dev mode GPIO
			return wshw_soundbar_is_devmode() ? CMD_RET_FAILURE : CMD_RET_SUCCESS;
		case BUILD_TYPE_PROD:
			// DM Verity is always enabled for prod builds.
			return CMD_RET_SUCCESS;
		default:
			printf("Unknown build type!!!\n");
			return CMD_RET_FAILURE;
	}
}

U_BOOT_CMD(
	icicle_dm_verity, 1, 0, do_cmd_icicle_dm_verity,
	"Returns success if DM Verity rootfs check should be enabled",
	""
);
