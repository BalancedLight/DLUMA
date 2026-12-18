#include "../src/dlw_asset_mod_runtime.c"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#define CHECK(value) do { if (!(value)) { \
    fprintf(stderr, "line %d: %s\n", __LINE__, #value); return 1; \
} } while (0)

static int test_policy;
int dluma_frontend_map_scripts(void) { return test_policy; }

/* The resolver harness never calls the namespace construction and inventory
 * paths. Abort if a future test unexpectedly reaches one of their dependencies. */
static void unexpected(const char *name)
{
    fprintf(stderr, "Unexpected harness dependency: %s\n", name);
    abort();
}
DlumaRuntime g_dluma;
WCHAR dluma_wascii_lower(WCHAR v) { (void)v; unexpected(__func__); return 0; }
int dluma_wstricmp(const WCHAR *a, const WCHAR *b)
{ (void)a; (void)b; unexpected(__func__); return 0; }
unsigned int dluma_u64_to_text(ULONGLONG v, char *s, unsigned int n)
{ (void)v; (void)s; (void)n; unexpected(__func__); return 0; }
void dluma_wstr_copy(WCHAR *d, unsigned int n, const WCHAR *s)
{ (void)d; (void)n; (void)s; unexpected(__func__); }
void dluma_wstr_append(WCHAR *d, unsigned int n, const WCHAR *s)
{ (void)d; (void)n; (void)s; unexpected(__func__); }
void dluma_path_dirname(WCHAR *p) { (void)p; unexpected(__func__); }
void dluma_free(void *p) { (void)p; unexpected(__func__); }
void *dluma_alloc(SIZE_T n) { (void)n; unexpected(__func__); return 0; }
int dluma_mkdirs(const WCHAR *p) { (void)p; unexpected(__func__); return 0; }
void dluma_sha256_bytes_hex(const void *p, SIZE_T n, char out[DLUMA_SHA256_HEX_CAPACITY])
{ (void)p; (void)n; (void)out; unexpected(__func__); }
int dluma_sha256_handle_hex(HANDLE f, ULONGLONG n, char out[DLUMA_SHA256_HEX_CAPACITY])
{ (void)f; (void)n; (void)out; unexpected(__func__); return 0; }
void dluma_log_pair(const char *a, const char *b, const char *c)
{ (void)a; (void)b; (void)c; unexpected(__func__); }
void dluma_log_u64(const char *a, const char *b, ULONGLONG c)
{ (void)a; (void)b; (void)c; unexpected(__func__); }
unsigned int dluma_asset_mods_snapshot_sources(
    DlumaAssetModSourceSnapshot *o, unsigned int n, ULONGLONG *r)
{ (void)o; (void)n; (void)r; unexpected(__func__); return 0; }
int dluma_asset_mods_commit_effective(ULONGLONG r)
{ (void)r; unexpected(__func__); return 0; }
ULONGLONG dluma_asset_mods_desired_revision(void)
{ unexpected(__func__); return 0; }
ULONGLONG dluma_asset_mods_effective_revision(void)
{ unexpected(__func__); return 0; }
int dluma_process_lifetime_source_register(
    const DlumaProcessLifetimeSourceRecord *r, unsigned int *i)
{ (void)r; (void)i; unexpected(__func__); return 0; }
int dluma_get_final_path_checked(HANDLE h, WCHAR *p, unsigned int n)
{ (void)h; (void)p; (void)n; unexpected(__func__); return 0; }

char dluma_ascii_lower(char c)
{
    return c >= 'A' && c <= 'Z' ? (char)(c + ('a' - 'A')) : c;
}

int dluma_stricmp(const char *a, const char *b)
{
    while (*a && dluma_ascii_lower(*a) == dluma_ascii_lower(*b)) { ++a; ++b; }
    return (int)(unsigned char)dluma_ascii_lower(*a) -
        (int)(unsigned char)dluma_ascii_lower(*b);
}

int dluma_contains_icase(const char *text, const char *needle)
{
    unsigned int i, j;
    if (!text || !needle || !needle[0]) return 0;
    for (i = 0; text[i]; ++i) {
        for (j = 0; needle[j] && text[i + j] &&
             dluma_ascii_lower(text[i + j]) == dluma_ascii_lower(needle[j]); ++j) {}
        if (!needle[j]) return 1;
    }
    return 0;
}

void dluma_str_copy(char *dst, unsigned int cap, const char *src)
{
    unsigned int i = 0;
    if (!dst || !cap) return;
    if (src) while (src[i] && i + 1U < cap) { dst[i] = src[i]; ++i; }
    dst[i] = 0;
}

void dluma_str_append(char *dst, unsigned int cap, const char *src)
{
    unsigned int len = (unsigned int)strlen(dst);
    if (len < cap) dluma_str_copy(dst + len, cap - len, src);
}

int dluma_utf8_to_wide(const char *src, WCHAR *dst, unsigned int cap)
{
    return MultiByteToWideChar(CP_UTF8, 0, src, -1, dst, (int)cap) > 0;
}

int dluma_wide_to_utf8(const WCHAR *src, char *dst, unsigned int cap)
{
    return WideCharToMultiByte(CP_UTF8, 0, src, -1, dst, (int)cap, 0, 0) > 0;
}

void dluma_path_join(WCHAR *dst, unsigned int cap, const WCHAR *left, const WCHAR *right)
{
    unsigned int i = 0;
    while (*left && i + 1U < cap) dst[i++] = *left++;
    if (i && dst[i - 1U] != L'\\' && dst[i - 1U] != L'/' && i + 1U < cap)
        dst[i++] = L'\\';
    while (*right && i + 1U < cap) dst[i++] = *right++;
    if (cap) dst[i] = 0;
}

int main(void)
{
    DlumaMapScriptStage scripted;
    DlumaAssetRuntimeStage assets;
    char alias[256], physical[512];
    uint32_t hits[4];
    void *source = 0;
    DWORD n;
    DlumaAssetRouteDiagnostics diagnostics;
    DlumaAssetRouteSample sample;
    memset(&scripted, 0, sizeof(scripted));
    dluma_str_copy(scripted.alias, sizeof(scripted.alias), "private_scripts");
    wcscpy_s(scripted.root, DLUMA_ARRAY_COUNT(scripted.root), L"C:\\private_scripts");
    scripted.namespace_source = (void*)(uintptr_t)1U;
    (void)dluma_atomic_pointer_exchange(&g_dluma_map_script_view, &scripted);
    g_dluma.config.developer_mode = 1;
    test_policy = 1;

    CHECK(!dluma_asset_mod_runtime_resolve_open("data/maps/my map/my map_spawn.scr",
        alias, sizeof(alias), 0, 0, 0));
    dluma_asset_mod_runtime_select_map("My Map");
    CHECK(dluma_asset_mod_runtime_has_overrides());
    CHECK(dluma_asset_mod_runtime_resolve_open("DATA\\MAPS\\MY MAP\\MY MAP_SPAWN.SCR",
        alias, sizeof(alias), physical, sizeof(physical), &source));
    CHECK(strcmp(alias, "private_scripts/spawn.scr") == 0);
    CHECK(dluma_asset_mod_runtime_script_alias(alias));
    CHECK(!dluma_asset_mod_runtime_script_alias("private_scripts_other/spawn.scr"));
    CHECK(strcmp(physical, "C:\\private_scripts\\spawn.scr") == 0);
    CHECK(source == scripted.namespace_source);
    CHECK(dluma_asset_mod_runtime_resolve_native(
        "C:/project/data/maps/my map/my map_events.scr", "C:/project/data",
        physical, sizeof(physical), &source));
    CHECK(strcmp(physical, "C:\\private_scripts\\events.scr") == 0);
    CHECK(dluma_asset_mod_runtime_resolve_open("maps/my map/my map_night_horde.scr",
        alias, sizeof(alias), 0, 0, 0));
    CHECK(dluma_asset_mod_runtime_resolve_open("data/quests/my map/my map_invoke.scr",
        alias, sizeof(alias), 0, 0, 0));
    CHECK(dluma_asset_mod_runtime_resolve_open("data/maps/my map/my map.startprop",
        alias, sizeof(alias), physical, sizeof(physical), &source) == -1);
    CHECK(strcmp(alias, "private_scripts/suppressed_missing") == 0);
    CHECK(strcmp(physical, "C:\\private_scripts\\suppressed_missing") == 0);
    CHECK(source == scripted.namespace_source);
    CHECK(dluma_asset_mod_runtime_resolve_native(
        "C:/project/data/maps/my map/my map.startprop", "C:/project/data",
        physical, sizeof(physical), &source) == -1);
    CHECK(dluma_asset_mod_runtime_resolve_open("data/quests/my map/first_quest.xml",
        alias, sizeof(alias), 0, 0, 0) == -1);
    CHECK(!dluma_asset_mod_runtime_resolve_open("data/quests/my map/sub/first_quest.xml",
        alias, sizeof(alias), 0, 0, 0));
    CHECK(!dluma_asset_mod_runtime_resolve_open("data/quests/other/first_quest.xml",
        alias, sizeof(alias), 0, 0, 0));
    CHECK(!dluma_asset_mod_runtime_resolve_open("data/maps/other/other.startprop",
        alias, sizeof(alias), 0, 0, 0));
    dluma_asset_mod_runtime_hidden_hits(hits);
    CHECK(hits[0] == 2U && hits[1] == 1U);
    dluma_asset_mod_runtime_script_hits(hits);
    CHECK(hits[0] == 1U && hits[1] == 1U && hits[2] == 1U && hits[3] == 1U);

    CHECK(!dluma_asset_mod_runtime_resolve_open("data/maps/other/other_spawn.scr",
        alias, sizeof(alias), 0, 0, 0));
    CHECK(!dluma_asset_mod_runtime_resolve_open("data/maps/my map/other_spawn.scr",
        alias, sizeof(alias), 0, 0, 0));
    CHECK(!dluma_asset_mod_runtime_resolve_open("data/maps/../my map/my map_spawn.scr",
        alias, sizeof(alias), 0, 0, 0));
    CHECK(!dluma_asset_mod_runtime_resolve_open("data/maps/my map/my map_spawn.scr/extra",
        alias, sizeof(alias), 0, 0, 0));
    CHECK(!dluma_asset_mod_runtime_resolve_open("data/maps/my map/my map_spawn.scr",
        alias, 4U, 0, 0, 0));
    CHECK(!dluma_asset_mod_runtime_resolve_open(0, alias, sizeof(alias), 0, 0, 0));
    CHECK(!dluma_asset_mod_runtime_resolve_native(
        "C:/outside/data/maps/my map/my map_spawn.scr", "C:/project/data",
        physical, sizeof(physical), &source));
    CHECK(!dluma_asset_mod_runtime_resolve_native(
        "C:/project/assets_pc/maps/my map/my map_spawn.scr", "C:/project/assets_pc",
        physical, sizeof(physical), &source));
    dluma_asset_mod_runtime_select_project(L"\\\\?\\C:\\project");
    dluma_asset_mod_runtime_select_map("My Map");
    CHECK(dluma_asset_mod_runtime_resolve_open(
        "C:/project/data/maps/my map/my map_spawn.scr", alias, sizeof(alias), 0, 0, 0) == 1);
    CHECK(!dluma_asset_mod_runtime_resolve_open(
        "C:/another/data/maps/my map/my map_spawn.scr", alias, sizeof(alias), 0, 0, 0));
    CHECK(!dluma_asset_mod_runtime_resolve_native(
        "C:/another/data/maps/my map/my map_spawn.scr", "C:/another/data",
        physical, sizeof(physical), &source));
    CHECK(dluma_asset_mod_runtime_resolve_open(
        "C:/project/data/maps/my map/my map.startprop", alias, sizeof(alias), 0, 0, 0) == -1);
    dluma_asset_mod_runtime_note_open(1, 1);
    dluma_asset_mod_runtime_note_open(1, 0);
    dluma_asset_mod_runtime_note_open(-1, 0);
    dluma_asset_mod_runtime_note_path("data/maps/my map/my map_spawn.scr", 1, 1, 0, 0);
    CHECK(dluma_asset_mod_runtime_take_sample(&sample));
    CHECK(sample.route == 1 && sample.kind == 1 &&
        strcmp(sample.path, "data/maps/my map/my map_spawn.scr") == 0);
    CHECK(!dluma_asset_mod_runtime_take_sample(&sample));
    dluma_asset_mod_runtime_route_diagnostics(&diagnostics);
    CHECK(diagnostics.selected_absolute_matches == 2U && diagnostics.replacements_opened == 1U &&
        diagnostics.replacements_failed == 1U && diagnostics.bypasses == 1U);
    test_policy = 0;
    CHECK(!dluma_asset_mod_runtime_has_overrides());
    CHECK(!dluma_asset_mod_runtime_resolve_open("data/maps/my map/my map_spawn.scr",
        alias, sizeof(alias), 0, 0, 0));
    CHECK(!dluma_asset_mod_runtime_resolve_open("data/maps/my map/my map.startprop",
        alias, sizeof(alias), 0, 0, 0));
    CHECK(!dluma_asset_mod_runtime_resolve_open("data/quests/my map/first_quest.xml",
        alias, sizeof(alias), 0, 0, 0));
    test_policy = 1;
    dluma_asset_mod_runtime_select_map("../my map");
    CHECK(!dluma_asset_mod_runtime_resolve_open("data/maps/my map/my map_spawn.scr",
        alias, sizeof(alias), 0, 0, 0));
    dluma_asset_mod_runtime_select_map("CON");
    CHECK(!dluma_asset_mod_runtime_resolve_open("data/maps/con/con_spawn.scr",
        alias, sizeof(alias), 0, 0, 0));
    dluma_asset_mod_runtime_select_map("My Map");

    memset(&assets, 0, sizeof(assets));
    n = GetEnvironmentVariableW(L"SystemRoot", assets.root, DLUMA_ARRAY_COUNT(assets.root));
    CHECK(n > 0U && n + 10U < DLUMA_ARRAY_COUNT(assets.root));
    wcscat_s(assets.root, DLUMA_ARRAY_COUNT(assets.root), L"\\System32");
    assets.ready = 1U;
    assets.enabled_count = 1U;
    assets.namespace_source = (void*)(uintptr_t)2U;
    dluma_str_copy(assets.alias, sizeof(assets.alias), "ordinary");
    (void)dluma_atomic_pointer_exchange(&g_dluma_asset_active_view, &assets);
    CHECK(dluma_asset_mod_runtime_resolve_open("data/maps/my map/my map_spawn.scr",
        alias, sizeof(alias), 0, 0, &source));
    CHECK(source == scripted.namespace_source && strcmp(alias, "private_scripts/spawn.scr") == 0);
    CHECK(dluma_asset_mod_runtime_resolve_open("kernel32.dll",
        alias, sizeof(alias), 0, 0, &source));
    CHECK(source == assets.namespace_source && strcmp(alias, "ordinary/kernel32.dll") == 0);
    dluma_asset_mod_runtime_select_map(0);
    CHECK(!dluma_asset_mod_runtime_resolve_open("data/maps/my map/my map_spawn.scr",
        alias, sizeof(alias), 0, 0, 0));
    dluma_asset_mod_runtime_script_hits(hits);
    CHECK(hits[0] == 3U && hits[1] == 1U && hits[2] == 1U && hits[3] == 1U);
    CHECK(!dluma_asset_mod_runtime_resolve_open("common_spawn.scr",alias,sizeof(alias),0,0,0));
    dluma_asset_mod_runtime_select_project(L"C:\\project");
    CHECK(dluma_asset_mod_runtime_resolve_open("C:/project/data/maps/my map/my map_spawn.scr",alias,sizeof(alias),0,0,0)==1);
    dluma_asset_mod_runtime_select_map("My Map");
    CHECK(dluma_asset_mod_runtime_resolve_open("my map_spawn.scr",alias,sizeof(alias),0,0,0)==1);
    CHECK(dluma_asset_mod_runtime_resolve_open("data/scripts/common_spawn.scr",alias,sizeof(alias),0,0,0)==1);
    CHECK(dluma_asset_mod_runtime_resolve_open("scripts/common_events.scr",alias,sizeof(alias),0,0,0)==1);
    CHECK(dluma_asset_mod_runtime_resolve_open("common_night_horde.scr",alias,sizeof(alias),0,0,0)==1);
    CHECK(!dluma_asset_mod_runtime_resolve_open("other_spawn.scr",alias,sizeof(alias),0,0,0));
    puts("Map script resolver tests passed.");
    return 0;
}
