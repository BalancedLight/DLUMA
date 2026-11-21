#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <intrin.h>
#include <string.h>
#include "dlw_editor_theme_profile.h"
extern void dluma_log_line(const char *, const char *);

/* Exact 6.2022.0317.2106 Editor only. Its QuestHub exporter uses the
 * display attribute name rather than the declared RTTI field name. */
#define RESPAWN_EXPORT_FIELD_RVA 0x152F5E0U
#define RESPAWN_EXPORT_CALL_RVA 0x12EBBEU
static volatile char *owned_byte;

int dluma_editor_respawn_export_start(void)
{
    static const unsigned char expected_call[] = {0x48,0x8d,0x15,0x1b,0x0a,0x40,0x01};
    static const char expected_name[] = "m_RespawnFlag";
    unsigned char *call = (unsigned char *)dluma_editor_theme_profile_address(
        DLUMA_EDITOR_THEME_PROFILE_EDITOR, RESPAWN_EXPORT_CALL_RVA, sizeof(expected_call));
    char *name = (char *)dluma_editor_theme_profile_address(
        DLUMA_EDITOR_THEME_PROFILE_EDITOR, RESPAWN_EXPORT_FIELD_RVA, sizeof(expected_name));
    DWORD old, ignored;
    if (!call || !name || memcmp(call, expected_call, sizeof(expected_call)) ||
        memcmp(name, expected_name, sizeof(expected_name))) return 0;
    if (!VirtualProtect(name + 9, 1, PAGE_READWRITE, &old)) return 0;
    if (_InterlockedCompareExchange8((volatile char *)name + 9, 0, 'F') != 'F') {
        (void)VirtualProtect(name + 9, 1, old, &ignored);
        return 0;
    }
    owned_byte = (volatile char *)name + 9;
    if (!VirtualProtect(name + 9, 1, old, &ignored))
        dluma_log_line("WARN", "editor_respawn_export_page_protection_restore_failed");
    dluma_log_line("INFO", "editor_respawn_export_field_corrected");
    return 1;
}

void dluma_editor_respawn_export_stop(void)
{
    volatile char *field = owned_byte;
    DWORD old, ignored;
    if (!field || !VirtualProtect((void *)field, 1, PAGE_READWRITE, &old)) return;
    if (_InterlockedCompareExchange8(field, 'F', 0) == 0)
        owned_byte = NULL;
    else
        dluma_log_line("WARN", "editor_respawn_export_field_changed_by_another_owner");
    if (!VirtualProtect((void *)field, 1, old, &ignored))
        dluma_log_line("WARN", "editor_respawn_export_page_protection_restore_failed");
}
