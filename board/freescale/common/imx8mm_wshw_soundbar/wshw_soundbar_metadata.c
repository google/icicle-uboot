/* Ported from viking verified boot */

#include <common.h>
#include <wshw_soundbar.h>

static const char* find_value(const char* metadata, size_t size, const char* key)
{
	const char* end = metadata + size;
	size_t key_len = strlen(key);

	while (metadata < end) {
		size_t remain = end - metadata;
		if (remain < (key_len + 2)) { break; }

		if ((!memcmp(metadata, key, key_len))
			&& metadata[key_len] == '=') {
			metadata += key_len + 1;
			const char* value = metadata;
			// Ensure that it's terminated
			for(; metadata < end; metadata++) {
				if (!(*metadata)) { return value; }
			}
		}

		// Skip to the next key
		while (metadata < end && (*metadata)) { metadata++; }
		if (metadata < end) { metadata++; }
	}

	return NULL;
}

cl_t wshw_soundbar_metadata_get_build_cl(const char* metadata, size_t size) {
	const char* build_cl = find_value(metadata, size, "build_cl");
	return build_cl ? simple_strtoull(build_cl, NULL, 10) : 0;
}

void wshw_soundbar_print_cl(cl_t cl) {
	static const cl_t radix = 10;
	char buf[30];
	char* b = buf + sizeof(buf);
	*(--b) = 0;
	do {
		if (b <= buf) { break; }
		*(--b) = '0' + (cl % radix);
		cl /= radix;
	} while(cl);
	puts(b);
}

