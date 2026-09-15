#include <common.h>
#include <wshw_soundbar.h>

#if defined(CONFIG_ICICLE_BUILD_TYPE)
static const char *kBuildType = CONFIG_ICICLE_BUILD_TYPE;
#else
static const char *kBuildType = "Unknown";
#endif

enum icicle_build_type_t icicle_build_type(void)
{
	if (strcmp(kBuildType, "dbg") == 0)
		return BUILD_TYPE_DEBUG;
	else if (strcmp(kBuildType, "dev") == 0)
		return BUILD_TYPE_DEV;
	else if (strcmp(kBuildType, "mfg") == 0)
		return BUILD_TYPE_MFG;
	else if (strcmp(kBuildType, "prod") == 0)
		return BUILD_TYPE_PROD;
	else if (strcmp(kBuildType, "ram") == 0)
		return BUILD_TYPE_RAM;
	else
		return BUILD_TYPE_UNKNOWN;
}

enum command_ret_t do_cmd_icicle_mfg_build(
		struct cmd_tbl_s *command_table,
		int flag,
		int argc,
		char* const argv[]) {
	enum icicle_build_type_t build_type = icicle_build_type();
	printf("Icicle build type: %d\n", build_type);
	switch (build_type) {
		case BUILD_TYPE_MFG:
			return CMD_RET_SUCCESS;
		case BUILD_TYPE_DEBUG:
		case BUILD_TYPE_DEV:
		case BUILD_TYPE_PROD:
		case BUILD_TYPE_RAM:
			return CMD_RET_FAILURE;
		default:
			printf("Unknown build type!!!\n");
			return CMD_RET_FAILURE;
	}
}

U_BOOT_CMD(
	icicle_mfg_build, 1, 0, do_cmd_icicle_mfg_build,
	"Returns success if this is a factory build",
	""
);