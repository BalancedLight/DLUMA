#include "dlw_lua54_stdlib.h"

/* Byte initializer, not one concatenated C string. Keep the authored Lua
 * editable in dlw_lua54_stdlib.lua and regenerate the include after edits. */
static const unsigned char dluma_lua54_stdlib_bytes[] = {
#include "generated/dlw_lua54_stdlib_bytes.inc"
};

const char* const g_dluma_lua54_stdlib_source =
    (const char*)dluma_lua54_stdlib_bytes;
const size_t g_dluma_lua54_stdlib_source_size =
    sizeof(dluma_lua54_stdlib_bytes) - 1u;
