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

static const unsigned char dluma_lua54_skills_bytes[] = {
#include "generated/dlw_lua54_skills_bytes.inc"
};

int dluma_lua54_stdlib_module(unsigned int index, const char** source, size_t* size)
{
    if (index != 1u || !source || !size) return 0;
    *source = (const char*)dluma_lua54_skills_bytes;
    *size = sizeof(dluma_lua54_skills_bytes) - 1u;
    return 1;
}
