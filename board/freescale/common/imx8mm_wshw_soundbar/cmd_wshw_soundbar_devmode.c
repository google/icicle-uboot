#include <common.h>
#include <command.h>
#include <wshw_soundbar.h>

#define CMD_DEVMODE_MAXARGS 1

enum command_ret_t do_cmd_wshw_soundbar_devmode(
		struct cmd_tbl_s *command_table,
		int flag,
		int argc,
		char* const argv[]) {
	return wshw_soundbar_is_devmode() ? CMD_RET_SUCCESS : CMD_RET_FAILURE;
}

U_BOOT_CMD(
	wshw_soundbar_devmode, CMD_DEVMODE_MAXARGS, 0, do_cmd_wshw_soundbar_devmode,
	"Returns success if wshw soundbar is in dev mode",
	""
);
