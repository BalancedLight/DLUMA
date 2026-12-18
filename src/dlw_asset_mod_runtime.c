#include "dlw_asset_mod_runtime.h"

#include "dlw_frontend_policy.h"
#include "dlw_path_security.h"
#include "dlw_project_owner_identity.h"
#include "dlw_sha256_internal.h"

#ifndef FILE_FLAG_SEQUENTIAL_SCAN
#define FILE_FLAG_SEQUENTIAL_SCAN 0x08000000UL
#endif
#ifndef ERROR_ALREADY_EXISTS
#define ERROR_ALREADY_EXISTS 183UL
#endif

__declspec(dllimport) BOOL WINAPI CopyFileW(
    LPCWSTR existing_file, LPCWSTR new_file, BOOL fail_if_exists);
__declspec(dllimport) BOOL WINAPI CreateHardLinkW(
    LPCWSTR new_file, LPCWSTR existing_file, void *security_attributes);

#define DLUMA_ASSET_RUNTIME_SOURCE_COUNT 1U
#define DLUMA_ASSET_RUNTIME_MAX_FILES 250000U
#define DLUMA_ASSET_RUNTIME_MAX_BYTES (64ULL * 1024ULL * 1024ULL * 1024ULL)
#define DLUMA_ASSET_RUNTIME_MAX_DEPTH 64U
#define DLUMA_MAP_SCRIPT_MAX_BYTES 65536U
#define DLUMA_MAP_SCRIPT_COUNT 4U
#define DLUMA_MAP_SCRIPT_MAP_CAPACITY 128U

typedef struct DlumaAssetRuntimeSource {
    DlumaProcessLifetimeSourceRecord record;
    HANDLE directory;
    unsigned char registered;
} DlumaAssetRuntimeSource;

typedef struct DlumaAssetRuntimeStage {
    WCHAR root[DLUMA_MAX_WPATH];
    char alias[128];
    void *namespace_source;
    char fingerprint[DLUMA_SHA256_HEX_CAPACITY];
    ULONGLONG revision;
    ULONGLONG bytes;
    unsigned int files;
    unsigned int enabled_count;
    unsigned char ready;
} DlumaAssetRuntimeStage;

static DlumaAssetModNativeAdapter g_dluma_asset_native;
static DlumaAssetRuntimeStage g_dluma_asset_prepared;
static DlumaAssetRuntimeStage g_dluma_asset_active;
static PVOID volatile g_dluma_asset_active_view;
static DlumaAssetRuntimeSource g_dluma_asset_sources[DLUMA_ASSET_RUNTIME_SOURCE_COUNT];
static volatile LONG g_dluma_asset_runtime_busy;
static ULONGLONG g_dluma_asset_stage_sequence;
static const char *g_dluma_asset_source_ids[DLUMA_ASSET_RUNTIME_SOURCE_COUNT] = {
    "dluma.asset.namespace"
};

typedef struct DlumaMapScriptStage {
    WCHAR root[DLUMA_MAX_WPATH];
    char alias[128];
    void *namespace_source;
    HANDLE directory;
    HANDLE files[DLUMA_MAP_SCRIPT_COUNT];
} DlumaMapScriptStage;

/* Published stages and their files are immutable for the process lifetime. */
static PVOID volatile g_dluma_map_script_view;
static volatile LONG g_dluma_map_script_installing;
static volatile LONG g_dluma_map_script_selection_lock;
static volatile LONG g_dluma_map_script_hits[DLUMA_MAP_SCRIPT_COUNT + 2U];
static char g_dluma_map_script_selected[DLUMA_MAP_SCRIPT_MAP_CAPACITY];
static char g_dluma_map_project_root[DLUMA_MAX_WPATH * 2U];
static volatile LONG g_dluma_asset_route_stats[4];
#define DLUMA_ASSET_ROUTE_SAMPLE_COUNT 16U
typedef struct DlumaAssetRouteSampleSlot {
    volatile LONG state;
    DlumaAssetRouteSample value;
} DlumaAssetRouteSampleSlot;
static DlumaAssetRouteSampleSlot g_dluma_asset_route_samples[DLUMA_ASSET_ROUTE_SAMPLE_COUNT];
static volatile LONG g_dluma_asset_route_sample_cursor;
static const char *g_dluma_map_script_files[DLUMA_MAP_SCRIPT_COUNT] = {
    "spawn.scr", "events.scr", "night_horde.scr", "invoke.scr"
};

static const WCHAR *dluma_asset_runtime_plain_path(const WCHAR *path)
{
    return path && path[0] == L'\\' && path[1] == L'\\' &&
        path[2] == L'?' && path[3] == L'\\' ? path + 4U : path;
}

static int dluma_asset_runtime_write(HANDLE file, const void *data, DWORD size)
{
    DWORD written = 0;
    return WriteFile(file, data, size, &written, 0) && written == size;
}

static int dluma_asset_runtime_directory(const WCHAR *path, HANDLE *handle_out,
                                      WCHAR *canonical, unsigned int capacity)
{
    BY_HANDLE_FILE_INFORMATION info;
    HANDLE directory = CreateFileW(path, FILE_READ_ATTRIBUTES,
        FILE_SHARE_READ | FILE_SHARE_WRITE, 0, OPEN_EXISTING,
        FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, 0);
    if (directory == INVALID_HANDLE_VALUE)
        return 0;
    if (!GetFileInformationByHandle(directory, &info) ||
        !(info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ||
        (info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) ||
        !dluma_get_final_path_checked(directory, canonical, capacity)) {
        CloseHandle(directory);
        return 0;
    }
    *handle_out = directory;
    return 1;
}

static int dluma_asset_runtime_under(const WCHAR *path, const WCHAR *root)
{
    SIZE_T length = wcslen(root);
    SIZE_T index;
    if (!length) return 0;
    for (index = 0; index < length; ++index) {
        WCHAR left = dluma_wascii_lower(path[index]);
        WCHAR right = dluma_wascii_lower(root[index]);
        if (!left || left != right) return 0;
    }
    return path[length] == L'\\' || path[length] == L'/';
}

static int dluma_asset_runtime_copy_file(const WCHAR *source,
    const WCHAR *destination, const WCHAR *provider_root,
    const WCHAR *relative, HANDLE manifest, DlumaAssetRuntimeStage *stage)
{
    HANDLE file;
    BY_HANDLE_FILE_INFORMATION info;
    LARGE_INTEGER size;
    WCHAR final_path[DLUMA_MAX_WPATH];
    char digest[DLUMA_SHA256_HEX_CAPACITY];
    char path_utf8[DLUMA_MAX_WPATH * 2U];
    WCHAR alias_wide[128], alias_root[DLUMA_MAX_WPATH];
    WCHAR alias_path[DLUMA_MAX_WPATH], parent[DLUMA_MAX_WPATH];
    if (GetFileAttributesW(destination) != INVALID_FILE_ATTRIBUTES)
        return 1;
    file = CreateFileW(source, GENERIC_READ, FILE_SHARE_READ, 0,
        OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_SEQUENTIAL_SCAN, 0);
    if (file == INVALID_HANDLE_VALUE)
        return 0;
    if (!GetFileInformationByHandle(file, &info) ||
        (info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) ||
        !GetFileSizeEx(file, &size) || size.QuadPart < 0 ||
        stage->files >= DLUMA_ASSET_RUNTIME_MAX_FILES ||
        (ULONGLONG)size.QuadPart > DLUMA_ASSET_RUNTIME_MAX_BYTES - stage->bytes ||
        !dluma_get_final_path_checked(file, final_path, DLUMA_ARRAY_COUNT(final_path)) ||
        !dluma_asset_runtime_under(final_path, provider_root) ||
        !dluma_sha256_handle_hex(file, DLUMA_ASSET_RUNTIME_MAX_BYTES, digest) ||
        !dluma_wide_to_utf8(relative, path_utf8, DLUMA_ARRAY_COUNT(path_utf8)) ||
        !CopyFileW(source, destination, TRUE) ||
        !dluma_asset_runtime_write(manifest, path_utf8, (DWORD)strlen(path_utf8) + 1U) ||
        !dluma_asset_runtime_write(manifest, digest, sizeof(digest))) {
        CloseHandle(file);
        return 0;
    }
    {
        const char *private_alias = stage->alias;
        while (*private_alias && *private_alias != '/') ++private_alias;
        if (*private_alias == '/') ++private_alias;
        if (!dluma_utf8_to_wide(private_alias, alias_wide, DLUMA_ARRAY_COUNT(alias_wide))) {
            CloseHandle(file);
            return 0;
        }
    }
    dluma_path_join(alias_root, DLUMA_ARRAY_COUNT(alias_root), stage->root, alias_wide);
    dluma_path_join(alias_path, DLUMA_ARRAY_COUNT(alias_path), alias_root, relative);
    dluma_wstr_copy(parent, DLUMA_ARRAY_COUNT(parent), alias_path);
    dluma_path_dirname(parent);
    dluma_mkdirs(parent);
    if (!CreateHardLinkW(alias_path, destination, 0) &&
        !CopyFileW(destination, alias_path, TRUE)) {
        CloseHandle(file);
        return 0;
    }
    stage->bytes += (ULONGLONG)size.QuadPart;
    ++stage->files;
    CloseHandle(file);
    return 1;
}

static int dluma_asset_runtime_copy_tree(const WCHAR *source_root,
    const WCHAR *stage_root, const WCHAR *provider_root,
    const WCHAR *relative, unsigned int depth, HANDLE manifest,
    DlumaAssetRuntimeStage *stage)
{
    WCHAR source[DLUMA_MAX_WPATH], destination[DLUMA_MAX_WPATH];
    WCHAR pattern[DLUMA_MAX_WPATH], canonical[DLUMA_MAX_WPATH];
    HANDLE directory = INVALID_HANDLE_VALUE;
    HANDLE find = INVALID_HANDLE_VALUE;
    WIN32_FIND_DATAW entry;
    int result = 0;
    if (depth > DLUMA_ASSET_RUNTIME_MAX_DEPTH ||
        wcslen(source_root) + wcslen(relative) + 4U >= DLUMA_MAX_WPATH ||
        wcslen(stage_root) + wcslen(relative) + 4U >= DLUMA_MAX_WPATH)
        return 0;
    dluma_path_join(source, DLUMA_ARRAY_COUNT(source), source_root, relative);
    dluma_path_join(destination, DLUMA_ARRAY_COUNT(destination), stage_root, relative);
    if (!dluma_asset_runtime_directory(source, &directory, canonical,
            DLUMA_ARRAY_COUNT(canonical)) ||
        !dluma_asset_runtime_under(canonical, provider_root))
        goto done;
    if (!CreateDirectoryW(destination, 0) && GetLastError() != ERROR_ALREADY_EXISTS)
        goto done;
    if ((GetFileAttributesW(destination) & FILE_ATTRIBUTE_REPARSE_POINT) != 0U)
        goto done;
    dluma_path_join(pattern, DLUMA_ARRAY_COUNT(pattern), source, L"*");
    find = FindFirstFileW(pattern, &entry);
    if (find == INVALID_HANDLE_VALUE) {
        result = GetLastError() == ERROR_FILE_NOT_FOUND;
        goto done;
    }
    do {
        WCHAR next_relative[DLUMA_MAX_WPATH];
        WCHAR next_source[DLUMA_MAX_WPATH], next_destination[DLUMA_MAX_WPATH];
        if (dluma_wstricmp(entry.cFileName, L".") == 0 || dluma_wstricmp(entry.cFileName, L"..") == 0)
            continue;
        if ((entry.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) ||
            wcslen(relative) + wcslen(entry.cFileName) + 2U >= DLUMA_MAX_WPATH)
            goto done;
        dluma_path_join(next_relative, DLUMA_ARRAY_COUNT(next_relative), relative, entry.cFileName);
        if (entry.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            if (!dluma_asset_runtime_copy_tree(source_root, stage_root,
                    provider_root, next_relative, depth + 1U, manifest, stage))
                goto done;
        } else {
            dluma_path_join(next_source, DLUMA_ARRAY_COUNT(next_source), source_root, next_relative);
            dluma_path_join(next_destination, DLUMA_ARRAY_COUNT(next_destination), stage_root, next_relative);
            if (!dluma_asset_runtime_copy_file(next_source, next_destination,
                    provider_root, next_relative, manifest, stage))
                goto done;
        }
    } while (FindNextFileW(find, &entry));
    result = GetLastError() == ERROR_NO_MORE_FILES;
done:
    if (find != INVALID_HANDLE_VALUE) FindClose(find);
    if (directory != INVALID_HANDLE_VALUE) CloseHandle(directory);
    return result;
}

int dluma_asset_mod_runtime_prepare(void)
{
    DlumaAssetModSourceSnapshot *sources;
    DlumaAssetRuntimeStage stage;
    WCHAR cache[DLUMA_MAX_WPATH], name[96], manifest_path[DLUMA_MAX_WPATH];
    WCHAR module_canonical[DLUMA_MAX_WPATH], cache_canonical[DLUMA_MAX_WPATH];
    WCHAR stage_canonical[DLUMA_MAX_WPATH];
    HANDLE module_directory = INVALID_HANDLE_VALUE;
    HANDLE cache_directory = INVALID_HANDLE_VALUE;
    HANDLE stage_directory = INVALID_HANDLE_VALUE;
    HANDLE manifest = INVALID_HANDLE_VALUE;
    unsigned int count, index;
    ULONGLONG revision = 0;
    int result = 0;
    if (g_dluma_asset_prepared.ready && g_dluma_asset_prepared.revision ==
            dluma_asset_mods_desired_revision())
        return 1;
    sources = (DlumaAssetModSourceSnapshot*)dluma_alloc(DLUMA_ASSET_MOD_MAX_ITEMS * sizeof(*sources));
    if (!sources) return 0;
    count = dluma_asset_mods_snapshot_sources(sources, DLUMA_ASSET_MOD_MAX_ITEMS, &revision);
    memset(&stage, 0, sizeof(stage));
    stage.revision = revision;
    stage.enabled_count = count;
    dluma_path_join(cache, DLUMA_ARRAY_COUNT(cache), g_dluma.module_dir, L"dluma_runtime\\asset_mods");
    dluma_mkdirs(cache);
    if (!dluma_asset_runtime_directory(g_dluma.module_dir, &module_directory,
            module_canonical, DLUMA_ARRAY_COUNT(module_canonical)) ||
        !dluma_asset_runtime_directory(cache, &cache_directory,
            cache_canonical, DLUMA_ARRAY_COUNT(cache_canonical)) ||
        !dluma_asset_runtime_under(cache_canonical, module_canonical))
        goto done;
    {
        char suffix[96], number[32];
        dluma_str_copy(suffix, DLUMA_ARRAY_COUNT(suffix), "stack_");
        dluma_u64_to_text(GetCurrentProcessId(), number, DLUMA_ARRAY_COUNT(number));
        dluma_str_append(suffix, DLUMA_ARRAY_COUNT(suffix), number);
        dluma_str_append(suffix, DLUMA_ARRAY_COUNT(suffix), "_");
        dluma_u64_to_text(revision, number, DLUMA_ARRAY_COUNT(number));
        dluma_str_append(suffix, DLUMA_ARRAY_COUNT(suffix), number);
        dluma_str_append(suffix, DLUMA_ARRAY_COUNT(suffix), "_");
        dluma_u64_to_text(++g_dluma_asset_stage_sequence, number, DLUMA_ARRAY_COUNT(number));
        dluma_str_append(suffix, DLUMA_ARRAY_COUNT(suffix), number);
        if (!dluma_utf8_to_wide(suffix, name, DLUMA_ARRAY_COUNT(name))) goto done;
        dluma_str_copy(stage.alias, DLUMA_ARRAY_COUNT(stage.alias), suffix);
        dluma_str_append(stage.alias, DLUMA_ARRAY_COUNT(stage.alias), "/__dluma_assets_");
        dluma_str_append(stage.alias, DLUMA_ARRAY_COUNT(stage.alias), suffix);
    }
    dluma_path_join(stage.root, DLUMA_ARRAY_COUNT(stage.root), cache, name);
    if (!CreateDirectoryW(stage.root, 0) ||
        !dluma_asset_runtime_directory(stage.root, &stage_directory,
            stage_canonical, DLUMA_ARRAY_COUNT(stage_canonical)) ||
        !dluma_asset_runtime_under(stage_canonical, cache_canonical))
        goto done;
    dluma_path_join(manifest_path, DLUMA_ARRAY_COUNT(manifest_path), stage.root, L"stack.index");
    manifest = CreateFileW(manifest_path, GENERIC_READ | GENERIC_WRITE, 0, 0,
        CREATE_NEW, FILE_ATTRIBUTE_NORMAL, 0);
    if (manifest == INVALID_HANDLE_VALUE) goto done;
    for (index = 0; index < count; ++index) {
        WCHAR canonical[DLUMA_MAX_WPATH];
        HANDLE directory = INVALID_HANDLE_VALUE;
        unsigned int tree;
        static const WCHAR *trees[] = {L"data", L"assets_pc"};
        if (!dluma_asset_runtime_directory(sources[index].project_root,
                &directory, canonical, DLUMA_ARRAY_COUNT(canonical)))
            goto done;
        if (!dluma_asset_runtime_write(manifest, sources[index].id,
                (DWORD)strlen(sources[index].id) + 1U) ||
            !dluma_asset_runtime_write(manifest, sources[index].fingerprint,
                sizeof(sources[index].fingerprint))) {
            CloseHandle(directory);
            goto done;
        }
        for (tree = 0; tree < DLUMA_ARRAY_COUNT(trees); ++tree) {
            WCHAR path[DLUMA_MAX_WPATH];
            DWORD attributes;
            dluma_path_join(path, DLUMA_ARRAY_COUNT(path), sources[index].project_root, trees[tree]);
            attributes = GetFileAttributesW(path);
            if (attributes == INVALID_FILE_ATTRIBUTES) continue;
            if (!(attributes & FILE_ATTRIBUTE_DIRECTORY) ||
                (attributes & FILE_ATTRIBUTE_REPARSE_POINT) ||
                !dluma_asset_runtime_copy_tree(sources[index].project_root,
                    stage.root, canonical, trees[tree], 0, manifest, &stage)) {
                CloseHandle(directory);
                goto done;
            }
        }
        CloseHandle(directory);
    }
    if (!FlushFileBuffers(manifest) ||
        !dluma_sha256_handle_hex(manifest, 128ULL * 1024ULL * 1024ULL,
            stage.fingerprint) || revision != dluma_asset_mods_desired_revision())
        goto done;
    stage.ready = 1;
    g_dluma_asset_prepared = stage;
    result = 1;
done:
    if (manifest != INVALID_HANDLE_VALUE) CloseHandle(manifest);
    if (stage_directory != INVALID_HANDLE_VALUE) CloseHandle(stage_directory);
    if (cache_directory != INVALID_HANDLE_VALUE) CloseHandle(cache_directory);
    if (module_directory != INVALID_HANDLE_VALUE) CloseHandle(module_directory);
    dluma_free(sources);
    if (!result) dluma_log_pair("WARN", "asset_mod_stack_prepare", "failed");
    return result;
}

void dluma_asset_mod_runtime_set_adapter(const DlumaAssetModNativeAdapter *adapter)
{
    if (adapter) g_dluma_asset_native = *adapter;
}

static int dluma_asset_runtime_mount_namespace(void)
{
    DlumaAssetRuntimeSource *state = &g_dluma_asset_sources[0];
    DlumaProcessLifetimeSourceRecord record;
    WCHAR path[DLUMA_MAX_WPATH], canonical[DLUMA_MAX_WPATH];
    HANDLE directory = INVALID_HANDLE_VALUE;
    BY_HANDLE_FILE_INFORMATION info;
    if (state->registered) return 1;
    if (!g_dluma_asset_native.mount_directory) return 0;
    memset(&record, 0, sizeof(record));
    dluma_path_join(path, DLUMA_ARRAY_COUNT(path), g_dluma.module_dir, L"dluma_runtime\\asset_mods");
    dluma_mkdirs(path);
    if (!dluma_asset_runtime_directory(path, &directory, canonical, DLUMA_ARRAY_COUNT(canonical)) ||
        !GetFileInformationByHandle(directory, &info) ||
        !dluma_wide_to_utf8(dluma_asset_runtime_plain_path(canonical),
            record.requested_mount_path, DLUMA_ARRAY_COUNT(record.requested_mount_path))) {
        if (directory != INVALID_HANDLE_VALUE) CloseHandle(directory);
        return 0;
    }
    record.owner_kind = DLUMA_SOURCE_OWNER_ASSET_MOD;
    dluma_str_copy(record.owner_id, DLUMA_ARRAY_COUNT(record.owner_id), g_dluma_asset_source_ids[0]);
    record.runtime_source_type = DLUMA_PROCESS_SOURCE_RUNTIME_DIRECTORY;
    record.source_flags = 8U;
    record.volume_serial = info.dwVolumeSerialNumber;
    record.file_index_high = info.nFileIndexHigh;
    record.file_index_low = info.nFileIndexLow;
    record.metadata_complete = 1;
    dluma_sha256_bytes_hex(record.requested_mount_path,
        strlen(record.requested_mount_path), record.content_sha256);
    if (!g_dluma_asset_native.mount_directory(record.requested_mount_path, record.source_flags,
            &record.source_object) || !record.source_object ||
        !dluma_process_lifetime_source_register(&record, 0)) {
        /* A successfully published source remains pinned if registration
         * fails; project admission reports the failure before any load. */
        state->directory = directory;
        state->record = record;
        return 0;
    }
    state->directory = directory;
    state->record = record;
    state->registered = 1;
    return 1;
}

int dluma_asset_mod_runtime_set_map_scripts(const char *spawn,
    const char *events, const char *night_horde, const char *invoke)
{
    const char *texts[DLUMA_MAP_SCRIPT_COUNT] = {spawn, events, night_horde, invoke};
    unsigned int sizes[DLUMA_MAP_SCRIPT_COUNT], index;
    WCHAR cache[DLUMA_MAX_WPATH], module_canonical[DLUMA_MAX_WPATH];
    WCHAR cache_canonical[DLUMA_MAX_WPATH], root_canonical[DLUMA_MAX_WPATH];
    WCHAR wide_alias[128];
    HANDLE module = INVALID_HANDLE_VALUE, cache_handle = INVALID_HANDLE_VALUE;
    HANDLE root_handle = INVALID_HANDLE_VALUE;
    DlumaMapScriptStage *stage = 0;
    int result = 0;
    const char *failure = "provider_already_installed_or_busy";
    if (dluma_atomic_pointer_load(&g_dluma_map_script_view) ||
        dluma_atomic_compare_exchange(&g_dluma_map_script_installing, 1, 0) != 0) {
        dluma_log_pair("WARN", "map_script_provider", failure);
        return 0;
    }
    if (dluma_atomic_pointer_load(&g_dluma_map_script_view)) goto done;
    failure = "invalid_script_text";
    for (index = 0; index < DLUMA_MAP_SCRIPT_COUNT; ++index) {
        unsigned int size = 0;
        if (!texts[index]) goto done;
        while (size <= DLUMA_MAP_SCRIPT_MAX_BYTES && texts[index][size]) ++size;
        if (size == 0U || size > DLUMA_MAP_SCRIPT_MAX_BYTES) goto done;
        sizes[index] = size;
    }
    failure = "asset_namespace_unavailable";
    if (!dluma_asset_runtime_mount_namespace() ||
        !g_dluma_asset_native.refresh_namespace)
        goto done;
    failure = "allocation_failed";
    stage = (DlumaMapScriptStage*)dluma_alloc(sizeof(*stage));
    if (!stage) goto done;
    memset(stage, 0, sizeof(*stage));
    stage->directory = INVALID_HANDLE_VALUE;
    for (index = 0; index < DLUMA_MAP_SCRIPT_COUNT; ++index)
        stage->files[index] = INVALID_HANDLE_VALUE;
    {
        char number[32];
        dluma_str_copy(stage->alias, sizeof(stage->alias), "map_scripts_");
        dluma_u64_to_text(GetCurrentProcessId(), number, sizeof(number));
        dluma_str_append(stage->alias, sizeof(stage->alias), number);
        dluma_str_append(stage->alias, sizeof(stage->alias), "_");
        dluma_u64_to_text(GetTickCount64(), number, sizeof(number));
        dluma_str_append(stage->alias, sizeof(stage->alias), number);
        dluma_str_append(stage->alias, sizeof(stage->alias), "_");
        dluma_u64_to_text(++g_dluma_asset_stage_sequence, number, sizeof(number));
        dluma_str_append(stage->alias, sizeof(stage->alias), number);
    }
    dluma_path_join(cache, DLUMA_ARRAY_COUNT(cache), g_dluma.module_dir,
        L"dluma_runtime\\asset_mods");
    failure = "cache_path_unavailable";
    if (!dluma_asset_runtime_directory(g_dluma.module_dir, &module,
            module_canonical, DLUMA_ARRAY_COUNT(module_canonical)) ||
        !dluma_asset_runtime_directory(cache, &cache_handle,
            cache_canonical, DLUMA_ARRAY_COUNT(cache_canonical)) ||
        !dluma_asset_runtime_under(cache_canonical, module_canonical) ||
        !dluma_utf8_to_wide(stage->alias, wide_alias, DLUMA_ARRAY_COUNT(wide_alias)) ||
        wcslen(cache) + wcslen(wide_alias) + 32U >= DLUMA_MAX_WPATH)
        goto done;
    dluma_path_join(stage->root, DLUMA_ARRAY_COUNT(stage->root), cache, wide_alias);
    failure = "private_directory_unavailable";
    if (!CreateDirectoryW(stage->root, 0) ||
        !dluma_asset_runtime_directory(stage->root, &root_handle,
            root_canonical, DLUMA_ARRAY_COUNT(root_canonical)) ||
        !dluma_asset_runtime_under(root_canonical, cache_canonical))
        goto done;
    failure = "script_stage_or_validation_failed";
    for (index = 0; index < DLUMA_MAP_SCRIPT_COUNT; ++index) {
        WCHAR name[32], path[DLUMA_MAX_WPATH];
        char expected[DLUMA_SHA256_HEX_CAPACITY], actual[DLUMA_SHA256_HEX_CAPACITY];
        BY_HANDLE_FILE_INFORMATION info;
        HANDLE file;
        int written;
        if (!dluma_utf8_to_wide(g_dluma_map_script_files[index], name,
                DLUMA_ARRAY_COUNT(name))) goto done;
        dluma_path_join(path, DLUMA_ARRAY_COUNT(path), stage->root, name);
        file = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ, 0,
            CREATE_NEW, FILE_ATTRIBUTE_NORMAL, 0);
        if (file == INVALID_HANDLE_VALUE) goto done;
        written = dluma_asset_runtime_write(file, texts[index], sizes[index]) &&
            FlushFileBuffers(file);
        CloseHandle(file);
        if (!written) goto done;
        file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, 0,
            OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT, 0);
        if (file == INVALID_HANDLE_VALUE) goto done;
        stage->files[index] = file;
        dluma_sha256_bytes_hex(texts[index], sizes[index], expected);
        if (!GetFileInformationByHandle(file, &info) ||
            (info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) ||
            !dluma_sha256_handle_hex(file, DLUMA_MAP_SCRIPT_MAX_BYTES, actual) ||
            dluma_stricmp(expected, actual) != 0)
            goto done;
    }
    failure = "namespace_refresh_failed";
    if (!g_dluma_asset_native.refresh_namespace(
            g_dluma_asset_sources[0].record.requested_mount_path))
        goto done;
    stage->namespace_source = g_dluma_asset_sources[0].record.source_object;
    stage->directory = root_handle;
    root_handle = INVALID_HANDLE_VALUE;
    (void)dluma_atomic_pointer_exchange(&g_dluma_map_script_view, stage);
    stage = 0;
    result = 1;
done:
    if (root_handle != INVALID_HANDLE_VALUE) CloseHandle(root_handle);
    if (cache_handle != INVALID_HANDLE_VALUE) CloseHandle(cache_handle);
    if (module != INVALID_HANDLE_VALUE) CloseHandle(module);
    if (stage) {
        for (index = 0; index < DLUMA_MAP_SCRIPT_COUNT; ++index)
            if (stage->files[index] != INVALID_HANDLE_VALUE) CloseHandle(stage->files[index]);
        if (stage->directory != INVALID_HANDLE_VALUE) CloseHandle(stage->directory);
        dluma_free(stage);
    }
    dluma_atomic_exchange(&g_dluma_map_script_installing, 0);
    dluma_log_pair(result ? "INFO" : "WARN", "map_script_provider",
        result ? "installed" : failure);
    return result;
}

void dluma_asset_mod_runtime_select_map(const char *name)
{
    char selected[DLUMA_MAP_SCRIPT_MAP_CAPACITY];
    unsigned int index = 0;
    memset(selected, 0, sizeof(selected));
    if (name && dluma_valid_map_segment(name))
        while (name[index]) {
            selected[index] = dluma_ascii_lower(name[index]);
            ++index;
        }
    while (dluma_atomic_compare_exchange(&g_dluma_map_script_selection_lock, 1, 0) != 0)
        Sleep(0);
    memcpy(g_dluma_map_script_selected, selected, sizeof(selected));
    dluma_atomic_exchange(&g_dluma_map_script_selection_lock, 0);
}

/* Canonical DOS roots and Win32 extended DOS paths refer to the same source. */
static void dluma_asset_runtime_normalize_extended(char *path)
{
    SIZE_T i;
    SIZE_T length = strlen(path);
    if (length < 4U || path[0] != '/' || path[1] != '/' || path[2] != '?' || path[3] != '/') return;
    if (length >= 8U && path[4] == 'u' && path[5] == 'n' && path[6] == 'c' && path[7] == '/') {
        path[0] = '/'; path[1] = '/';
        for (i = 0; path[8U + i]; ++i) path[2U + i] = path[8U + i];
        path[2U + i] = 0;
    } else {
        for (i = 0; path[4U + i]; ++i) path[i] = path[4U + i];
        path[i] = 0;
    }
}

void dluma_asset_mod_runtime_select_project(const WCHAR *root)
{
    char normalized[DLUMA_MAX_WPATH * 2U] = {0};
    unsigned int i;
    if (root && root[0] && dluma_wide_to_utf8(root, normalized, sizeof(normalized))) {
        for (i = 0; normalized[i]; ++i)
            normalized[i] = normalized[i] == '\\' ? '/' : dluma_ascii_lower(normalized[i]);
        dluma_asset_runtime_normalize_extended(normalized);
        i = (unsigned int)strlen(normalized);
        while (i > 3U && normalized[i - 1U] == '/') normalized[--i] = 0;
    }
    while (dluma_atomic_compare_exchange(&g_dluma_map_script_selection_lock, 1, 0) != 0)
        Sleep(0);
    if (strcmp(g_dluma_map_project_root, normalized) != 0)
        g_dluma_map_script_selected[0] = 0;
    memcpy(g_dluma_map_project_root, normalized, sizeof(normalized));
    dluma_atomic_exchange(&g_dluma_map_script_selection_lock, 0);
}

static void dluma_asset_runtime_note_route(unsigned int index)
{
    LONG current = dluma_atomic_compare_exchange(&g_dluma_asset_route_stats[index], 0, 0);
    while (current < 0x7fffffffL) {
        LONG previous = dluma_atomic_compare_exchange(&g_dluma_asset_route_stats[index],
            current + 1, current);
        if (previous == current) break;
        current = previous;
    }
}

void dluma_asset_mod_runtime_note_open(int route, int succeeded)
{
    if (route < 0) dluma_asset_runtime_note_route(3U);
    else if (route > 0) dluma_asset_runtime_note_route(succeeded ? 1U : 2U);
}

void dluma_asset_mod_runtime_route_diagnostics(DlumaAssetRouteDiagnostics *out)
{
    if (!out) return;
    out->selected_absolute_matches = (uint32_t)dluma_atomic_compare_exchange(&g_dluma_asset_route_stats[0], 0, 0);
    out->replacements_opened = (uint32_t)dluma_atomic_compare_exchange(&g_dluma_asset_route_stats[1], 0, 0);
    out->replacements_failed = (uint32_t)dluma_atomic_compare_exchange(&g_dluma_asset_route_stats[2], 0, 0);
    out->bypasses = (uint32_t)dluma_atomic_compare_exchange(&g_dluma_asset_route_stats[3], 0, 0);
}

void dluma_asset_mod_runtime_note_path(const char *path, int route,
    uint32_t kind, uint32_t mode, uint32_t flags)
{
    unsigned int slot;
    DlumaAssetRouteSampleSlot *sample;
    if (!path || !g_dluma.config.developer_mode || !dluma_frontend_map_scripts() ||
        !(dluma_contains_icase(path, "_spawn.scr") || dluma_contains_icase(path, "_horde.scr") ||
          dluma_contains_icase(path, "_quest.xml") || dluma_contains_icase(path, "startprop") ||
          dluma_contains_icase(path, "_events.scr") || dluma_contains_icase(path, "_invoke.scr")))
        return;
    slot = (unsigned int)dluma_atomic_increment(&g_dluma_asset_route_sample_cursor) %
        DLUMA_ASSET_ROUTE_SAMPLE_COUNT;
    sample = &g_dluma_asset_route_samples[slot];
    if (dluma_atomic_compare_exchange(&sample->state, 1, 0) != 0) return;
    dluma_str_copy(sample->value.path, sizeof(sample->value.path), path);
    sample->value.route = route;
    sample->value.kind = kind;
    sample->value.mode = mode;
    sample->value.flags = flags;
    dluma_atomic_exchange(&sample->state, 2);
}

int dluma_asset_mod_runtime_take_sample(DlumaAssetRouteSample *out)
{
    unsigned int index;
    if (!out) return 0;
    for (index = 0; index < DLUMA_ASSET_ROUTE_SAMPLE_COUNT; ++index) {
        DlumaAssetRouteSampleSlot *sample = &g_dluma_asset_route_samples[index];
        if (dluma_atomic_compare_exchange(&sample->state, 3, 2) != 2) continue;
        *out = sample->value;
        dluma_atomic_exchange(&sample->state, 0);
        return 1;
    }
    return 0;
}

void dluma_asset_mod_runtime_script_hits(uint32_t out[4])
{
    unsigned int index;
    if (!out) return;
    for (index = 0; index < DLUMA_MAP_SCRIPT_COUNT; ++index)
        out[index] = (uint32_t)dluma_atomic_compare_exchange(
            &g_dluma_map_script_hits[index], 0, 0);
}

void dluma_asset_mod_runtime_hidden_hits(uint32_t out[2])
{
    if (!out) return;
    out[0] = (uint32_t)dluma_atomic_compare_exchange(&g_dluma_map_script_hits[4], 0, 0);
    out[1] = (uint32_t)dluma_atomic_compare_exchange(&g_dluma_map_script_hits[5], 0, 0);
}

static void dluma_asset_runtime_note_map_script_hit(unsigned int index)
{
    LONG current = dluma_atomic_compare_exchange(&g_dluma_map_script_hits[index], 0, 0);
    while (current < 0x7fffffffL) {
        LONG previous = dluma_atomic_compare_exchange(
            &g_dluma_map_script_hits[index], current + 1, current);
        if (previous == current) break;
        current = previous;
    }
}

int dluma_asset_mod_runtime_apply(int consumers_released)
{
    int result = 0;
    DlumaAssetRuntimeStage *published = 0;
    ULONGLONG desired = dluma_asset_mods_desired_revision();
    if (!g_dluma_asset_native.mount_directory)
        return dluma_asset_mods_snapshot_sources(0, 0, &desired) == 0
            ? dluma_asset_mods_commit_effective(desired) : 0;
    if (!dluma_asset_runtime_mount_namespace()) return 0;
    if (g_dluma_asset_active.ready && desired == g_dluma_asset_active.revision)
        return 1;
    if (!consumers_released ||
        dluma_atomic_compare_exchange(&g_dluma_asset_runtime_busy, 1, 0) != 0)
        return 0;
    if (!dluma_asset_mod_runtime_prepare()) goto done;
    if (!g_dluma_asset_native.refresh_namespace ||
        !g_dluma_asset_native.refresh_namespace(g_dluma_asset_sources[0].record.requested_mount_path))
        goto done;
    published = (DlumaAssetRuntimeStage*)dluma_alloc(sizeof(*published));
    if (!published) goto done;
    *published = g_dluma_asset_prepared;
    published->namespace_source = g_dluma_asset_sources[0].record.source_object;
    if (!dluma_asset_mods_commit_effective(g_dluma_asset_prepared.revision)) goto done;
    /* All generations share the same registered namespace. Existing native
     * consumers retain their source identity and frozen files while the new
     * resolver starts selecting this generation for subsequent loads. */
    g_dluma_asset_active = g_dluma_asset_prepared;
    /* Readers capture one complete generation, including the actual source.
     * Older snapshots remain available with their generation's frozen files. */
    (void)dluma_atomic_pointer_exchange(&g_dluma_asset_active_view, published);
    published = 0;
    result = 1;
    dluma_log_u64("INFO", "asset_mod_stack_applied_revision", g_dluma_asset_active.revision);
    dluma_log_u64("INFO", "asset_mod_stack_file_count", g_dluma_asset_active.files);
done:
    if (published) dluma_free(published);
    dluma_atomic_exchange(&g_dluma_asset_runtime_busy, 0);
    return result;
}
int dluma_asset_mod_runtime_validate_source(const DlumaProcessLifetimeSourceRecord *record)
{
    unsigned int index;
    if (!record || record->owner_kind != DLUMA_SOURCE_OWNER_ASSET_MOD)
        return 0;
    for (index = 0; index < DLUMA_ASSET_RUNTIME_SOURCE_COUNT; ++index) {
        const DlumaAssetRuntimeSource *state = &g_dluma_asset_sources[index];
        if (state->registered && state->record.source_object == record->source_object &&
            state->record.source_flags == record->source_flags &&
            dluma_stricmp(state->record.owner_id, record->owner_id) == 0 &&
            dluma_stricmp(state->record.requested_mount_path, record->requested_mount_path) == 0 &&
            dluma_stricmp(state->record.content_sha256, record->content_sha256) == 0 &&
            state->record.volume_serial == record->volume_serial &&
            state->record.file_index_high == record->file_index_high &&
            state->record.file_index_low == record->file_index_low)
            return 1;
    }
    return 0;
}

int dluma_asset_mod_runtime_source_owned(void *source)
{
    unsigned int index;
    if (!source) return 0;
    for (index = 0; index < DLUMA_ASSET_RUNTIME_SOURCE_COUNT; ++index)
        if (g_dluma_asset_sources[index].registered &&
            g_dluma_asset_sources[index].record.source_object == source)
            return 1;
    return 0;
}

int dluma_asset_mod_runtime_pending(void)
{
    return dluma_asset_mods_desired_revision() != dluma_asset_mods_effective_revision();
}

int dluma_asset_mod_runtime_has_overrides(void)
{
    const DlumaAssetRuntimeStage *active =
        (const DlumaAssetRuntimeStage*)dluma_atomic_pointer_load(&g_dluma_asset_active_view);
    return (active && active->ready && active->enabled_count && active->namespace_source) ||
        (dluma_frontend_map_scripts() &&
         dluma_atomic_pointer_load(&g_dluma_map_script_view) != 0);
}

int dluma_asset_mod_runtime_script_alias(const char *alias)
{
    const DlumaMapScriptStage *stage =
        (const DlumaMapScriptStage*)dluma_atomic_pointer_load(&g_dluma_map_script_view);
    SIZE_T n;
    if (!stage || !alias || !stage->alias[0]) return 0;
    n = strlen(stage->alias);
    return strlen(alias)>n && alias[n]=='/' && !memcmp(alias,stage->alias,n);
}

static int dluma_asset_runtime_resolve_map_script(const char *relative, int project_absolute,
    char *alias_out, unsigned int alias_capacity,
    char *physical_out, unsigned int physical_capacity, void **source_out)
{
    const DlumaMapScriptStage *stage =
        (const DlumaMapScriptStage*)dluma_atomic_pointer_load(&g_dluma_map_script_view);
    char selected[DLUMA_MAP_SCRIPT_MAP_CAPACITY], expected[512];
    unsigned int index;
    int scoped, canonical, shared=0;
    if (!stage || !dluma_frontend_map_scripts()) return 0;
    if (strlen(relative) >= 5U && memcmp(relative, "data/", 5U) == 0) relative += 5U;
    canonical=(strlen(relative)>=5U && !memcmp(relative,"maps/",5U)) ||
        (strlen(relative)>=7U && !memcmp(relative,"quests/",7U));
    if (!canonical) {
        const SIZE_T n=strlen(relative);
        if (n<5 || memcmp(relative+n-4U,".scr",4U)!=0) return 0;
        if (n>=8U && !memcmp(relative,"scripts/",8U)) relative+=8U;
        shared=!strcmp(relative,"common_spawn.scr") || !strcmp(relative,"common_events.scr") ||
            !strcmp(relative,"common_night_horde.scr");
    }
    while (dluma_atomic_compare_exchange(&g_dluma_map_script_selection_lock, 1, 0) != 0)
        Sleep(0);
    memcpy(selected, g_dluma_map_script_selected, sizeof(selected));
    scoped=g_dluma_map_project_root[0]!=0;
    dluma_atomic_exchange(&g_dluma_map_script_selection_lock, 0);
    /* A fully-qualified read beneath the selected project can precede
     * publication of the internal map name by the Workshop controller. */
    if (!selected[0] && canonical && scoped && project_absolute) {
        const char *leaf=relative+(relative[0]=='m'?5U:7U);
        unsigned int n=0;
        while (leaf[n] && leaf[n]!='/' && n+1U<sizeof(selected)) ++n;
        if (!n || leaf[n]!='/') return 0;
        memcpy(selected,leaf,n); selected[n]=0;
        if (!dluma_valid_map_segment(selected)) return 0;
    }
    if (!canonical && !scoped) return 0;
    if (!selected[0]) return 0;
    /* Hide the selected map's complete start properties and compiled quest
     * definitions for this session. The private alias intentionally does not
     * exist and lets the full-path route preserve its native return contract. */
    dluma_str_copy(expected, sizeof(expected), "maps/");
    dluma_str_append(expected, sizeof(expected), selected);
    dluma_str_append(expected, sizeof(expected), "/");
    dluma_str_append(expected, sizeof(expected), selected);
    dluma_str_append(expected, sizeof(expected), ".startprop");
    if (strcmp(relative, expected) == 0) {
        index = 4U;
        goto unavailable;
    }
    dluma_str_copy(expected, sizeof(expected), "quests/");
    dluma_str_append(expected, sizeof(expected), selected);
    dluma_str_append(expected, sizeof(expected), "/");
    {
        SIZE_T prefix = strlen(expected);
        SIZE_T length = strlen(relative);
        SIZE_T pos;
        int single_component = 1;
        static const char suffix[] = "_quest.xml";
        for (pos = prefix; pos < length; ++pos)
            if (relative[pos] == '/') { single_component = 0; break; }
        if (length > prefix + sizeof(suffix) - 1U &&
            memcmp(relative, expected, prefix) == 0 &&
            memcmp(relative + length - (sizeof(suffix) - 1U), suffix,
                sizeof(suffix) - 1U) == 0 &&
            single_component) {
            index = 5U;
            goto unavailable;
        }
    }
    for (index = 0; index < DLUMA_MAP_SCRIPT_COUNT; ++index) {
        WCHAR filename[32], physical[DLUMA_MAX_WPATH];
        static const char *suffixes[DLUMA_MAP_SCRIPT_COUNT] = {
            "_spawn.scr", "_events.scr", "_night_horde.scr", "_invoke.scr"
        };
        dluma_str_copy(expected, sizeof(expected), index == 3U ? "quests/" : "maps/");
        dluma_str_append(expected, sizeof(expected), selected);
        dluma_str_append(expected, sizeof(expected), "/");
        dluma_str_append(expected, sizeof(expected), selected);
        dluma_str_append(expected, sizeof(expected), suffixes[index]);
        if (shared) {
            if (index>=3U) continue;
            dluma_str_copy(expected,sizeof(expected),"common");
            dluma_str_append(expected,sizeof(expected),suffixes[index]);
        } else if (!canonical) {
            dluma_str_copy(expected,sizeof(expected),selected);
            dluma_str_append(expected,sizeof(expected),suffixes[index]);
        }
        if (dluma_stricmp(relative, expected) != 0) continue;
        if (alias_out && alias_capacity) {
            if (strlen(stage->alias) + strlen(g_dluma_map_script_files[index]) + 2U >
                    alias_capacity) return 0;
            dluma_str_copy(alias_out, alias_capacity, stage->alias);
            dluma_str_append(alias_out, alias_capacity, "/");
            dluma_str_append(alias_out, alias_capacity, g_dluma_map_script_files[index]);
        }
        if (physical_out && physical_capacity) {
            if (!dluma_utf8_to_wide(g_dluma_map_script_files[index], filename,
                    DLUMA_ARRAY_COUNT(filename))) return 0;
            dluma_path_join(physical, DLUMA_ARRAY_COUNT(physical), stage->root, filename);
            if (!dluma_wide_to_utf8(dluma_asset_runtime_plain_path(physical), physical_out, physical_capacity)) return 0;
        }
        if (source_out) *source_out = stage->namespace_source;
        dluma_asset_runtime_note_map_script_hit(index);
        return 1;
    }
    return 0;
unavailable:
    dluma_asset_runtime_note_map_script_hit(index);
    if (alias_out && alias_capacity) {
        static const char missing[] = "/suppressed_missing";
        if (strlen(stage->alias) + sizeof(missing) > alias_capacity) return 0;
        dluma_str_copy(alias_out, alias_capacity, stage->alias);
        dluma_str_append(alias_out, alias_capacity, missing);
    }
    if (physical_out && physical_capacity) {
        WCHAR path[DLUMA_MAX_WPATH];
        dluma_path_join(path, DLUMA_ARRAY_COUNT(path), stage->root, L"suppressed_missing");
        if (!dluma_wide_to_utf8(path, physical_out, physical_capacity)) return 0;
    }
    if (source_out) *source_out = stage->namespace_source;
    return -1;
}

static int dluma_asset_runtime_resolve_in_source(const char *path, const char *source_root,
    char *alias_out, unsigned int alias_capacity,
    char *physical_out, unsigned int physical_capacity, void **source_out)
{
    char normalized[DLUMA_MAX_WPATH * 2U], relative[DLUMA_MAX_WPATH * 2U];
    unsigned int length = 0, start = 0, index, candidate;
    int absolute = 0, payload_kind = 0, selected_absolute = 0;
    int selected_project_known = 0;
    static const char *prefixes[] = {"", "assets_pc/", "data/"};
    const DlumaAssetRuntimeStage *active =
        (const DlumaAssetRuntimeStage*)dluma_atomic_pointer_load(&g_dluma_asset_active_view);
    if (alias_out && alias_capacity) alias_out[0] = 0;
    if (physical_out && physical_capacity) physical_out[0] = 0;
    if (source_out) *source_out = 0;
    if (!path || !path[0])
        return 0;
    while (path[length] && length + 1U < DLUMA_ARRAY_COUNT(normalized)) {
        char value = path[length];
        if (value == ':') absolute = 1;
        normalized[length] = value == '\\' ? '/' : dluma_ascii_lower(value);
        ++length;
    }
    if (path[length]) return 0;
    normalized[length] = 0;
    dluma_asset_runtime_normalize_extended(normalized);
    length = (unsigned int)strlen(normalized);
    if (normalized[0] == '/') absolute = 1;
    if (absolute) {
        char root[DLUMA_MAX_WPATH * 2U] = {0};
        char selected_root[DLUMA_MAX_WPATH * 2U] = {0};
        unsigned int root_length = 0;
        if (dluma_frontend_map_scripts()) {
            unsigned int selected_length;
            while (dluma_atomic_compare_exchange(&g_dluma_map_script_selection_lock, 1, 0) != 0)
                Sleep(0);
            memcpy(selected_root, g_dluma_map_project_root, sizeof(selected_root));
            dluma_atomic_exchange(&g_dluma_map_script_selection_lock, 0);
            selected_length = (unsigned int)strlen(selected_root);
            selected_project_known = selected_length != 0;
            selected_absolute = selected_length && selected_length < length &&
                normalized[selected_length] == '/' &&
                memcmp(normalized, selected_root, selected_length) == 0;
        }
        if (source_root) {
            while (source_root[root_length] && root_length + 1U < DLUMA_ARRAY_COUNT(root)) {
                char value = source_root[root_length];
                root[root_length++] = value == '\\' ? '/' : dluma_ascii_lower(value);
            }
            if (source_root[root_length]) return 0;
            root[root_length] = 0;
            dluma_asset_runtime_normalize_extended(root);
        }
        root_length = (unsigned int)strlen(root);
        while (root_length && root[root_length - 1U] == '/') --root_length;
        if (!root_length || root_length >= length || normalized[root_length] != '/' ||
            memcmp(normalized, root, root_length) != 0) {
            memcpy(root, selected_root, sizeof(root));
            root_length = (unsigned int)strlen(root);
            if (!root_length || root_length >= length || normalized[root_length] != '/' ||
                memcmp(normalized, root, root_length) != 0) return 0;
        }
        start = root_length + 1U;
        if (root_length >= 5U && memcmp(root + root_length - 5U, "/data", 5U) == 0)
            payload_kind = 1;
        else if (root_length >= 10U && memcmp(root + root_length - 10U, "/assets_pc", 10U) == 0)
            payload_kind = 2;
    }
    while (normalized[start] == '.' && normalized[start + 1U] == '/') start += 2U;
    for (index = start; index < length; ++index)
        if (normalized[index] == ':' ||
            ((index == start || normalized[index - 1U] == '/') && normalized[index] == '.' &&
             (normalized[index + 1U] == '/' || normalized[index + 1U] == 0 ||
              (normalized[index + 1U] == '.' &&
               (normalized[index + 2U] == '/' || normalized[index + 2U] == 0)))))
            return 0;
    if (payload_kind != 2 && (!absolute || !selected_project_known || selected_absolute)) {
        int map_result = dluma_asset_runtime_resolve_map_script(normalized + start, selected_absolute,
            alias_out, alias_capacity, physical_out, physical_capacity, source_out);
        if (map_result) {
            if (selected_absolute) dluma_asset_runtime_note_route(0U);
            return map_result;
        }
    }
    if (!active || !active->ready || !active->enabled_count || !active->namespace_source)
        return 0;
    for (candidate = 0; candidate < DLUMA_ARRAY_COUNT(prefixes); ++candidate) {
        WCHAR wide[DLUMA_MAX_WPATH], physical[DLUMA_MAX_WPATH];
        DWORD attributes;
        if ((payload_kind == 1 && candidate != 2U) ||
            (payload_kind == 2 && candidate != 1U)) continue;
        if (!payload_kind && candidate &&
            ((length - start >= 5U && memcmp(normalized + start, "data/", 5U) == 0) ||
             (length - start >= 10U && memcmp(normalized + start, "assets_pc/", 10U) == 0)))
            break;
        dluma_str_copy(relative, DLUMA_ARRAY_COUNT(relative), prefixes[candidate]);
        dluma_str_append(relative, DLUMA_ARRAY_COUNT(relative), normalized + start);
        if (!dluma_utf8_to_wide(relative, wide, DLUMA_ARRAY_COUNT(wide)) ||
            wcslen(active->root) + wcslen(wide) + 2U >= DLUMA_MAX_WPATH)
            return 0;
        dluma_path_join(physical, DLUMA_ARRAY_COUNT(physical), active->root, wide);
        attributes = GetFileAttributesW(physical);
        if (attributes == INVALID_FILE_ATTRIBUTES ||
            (attributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)))
            continue;
        if (alias_out && alias_capacity) {
            if (strlen(active->alias) + strlen(relative) + 2U > alias_capacity)
                return 0;
            dluma_str_copy(alias_out, alias_capacity, active->alias);
            dluma_str_append(alias_out, alias_capacity, "/");
            dluma_str_append(alias_out, alias_capacity, relative);
        }
        if (physical_out && physical_capacity &&
            !dluma_wide_to_utf8(physical, physical_out, physical_capacity)) return 0;
        if (source_out) *source_out = active->namespace_source;
        return 1;
    }
    return 0;
}

int dluma_asset_mod_runtime_resolve_open(const char *path,
    char *alias_out, unsigned int alias_capacity,
    char *physical_out, unsigned int physical_capacity, void **source_out)
{
    return dluma_asset_runtime_resolve_in_source(path, 0, alias_out, alias_capacity,
        physical_out, physical_capacity, source_out);
}

int dluma_asset_mod_runtime_resolve_native(const char *path, const char *source_root,
    char *physical_out, unsigned int physical_capacity, void **source_out)
{
    return dluma_asset_runtime_resolve_in_source(path, source_root, 0, 0,
        physical_out, physical_capacity, source_out);
}

void *dluma_asset_mod_runtime_source_for_path(const char *physical_path)
{
    const DlumaAssetRuntimeSource *state = &g_dluma_asset_sources[0];
    SIZE_T index, length;
    if (!physical_path || !state->registered) return 0;
    length = strlen(state->record.requested_mount_path);
    for (index = 0; index < length; ++index) {
        char left = physical_path[index], right = state->record.requested_mount_path[index];
        if (!left) return 0;
        if (left == '\\') left = '/';
        if (right == '\\') right = '/';
        if (dluma_ascii_lower(left) != dluma_ascii_lower(right)) return 0;
    }
    if (physical_path[length] != '/' && physical_path[length] != '\\') return 0;
    return state->record.source_object;
}
