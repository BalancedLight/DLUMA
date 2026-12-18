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
static const unsigned char dluma_lua54_project_ranks_bytes[] = {
#include "generated/dlw_lua54_project_ranks_bytes.inc"
};
static const unsigned char dluma_lua54_secondary_slots_bytes[] = {
#include "generated/dlw_lua54_secondary_slots_bytes.inc"
};
static const unsigned char dluma_lua54_ui_actions_bytes[] = {
#include "generated/dlw_lua54_ui_actions_bytes.inc"
};
static const unsigned char dluma_lua54_owned_inventory_bytes[] = {
#include "generated/dlw_lua54_owned_inventory_bytes.inc"
};

int dluma_lua54_stdlib_module(unsigned int index, const char** source, size_t* size)
{
    if (!source || !size) return 0;
    switch (index) {
    case 1: *source = (const char*)dluma_lua54_skills_bytes;
        *size = sizeof(dluma_lua54_skills_bytes) - 1u; return 1;
    case 2: *source = (const char*)dluma_lua54_project_ranks_bytes;
        *size = sizeof(dluma_lua54_project_ranks_bytes) - 1u; return 1;
    case 3: *source = (const char*)dluma_lua54_secondary_slots_bytes;
        *size = sizeof(dluma_lua54_secondary_slots_bytes) - 1u; return 1;
    case 4: *source = (const char*)dluma_lua54_ui_actions_bytes;
        *size = sizeof(dluma_lua54_ui_actions_bytes) - 1u; return 1;
    case 5: *source = (const char*)dluma_lua54_owned_inventory_bytes;
        *size = sizeof(dluma_lua54_owned_inventory_bytes) - 1u; return 1;
    default: return 0;
    }
}
