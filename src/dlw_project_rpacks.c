#include "dlw_project_rpacks.h"

#include "core/dlw_project_rpack_manifest.h"
#include "dlw_animation_pack_runtime.h"
#include "dlw_log.h"
#include "dlw_path_security.h"

#include <string.h>

#define PACK_NATIVE_PATH 260U
#define PACK_MAX_PARENT_HANDLES 32U
#define PACK_MAX_BATCH_BYTES (1024ULL * 1024ULL * 1024ULL)
#define PACK_MAX_TABLE_BYTES (64ULL * 1024ULL * 1024ULL)
#define PACK_MAX_CHUNKS 256U

static const WCHAR g_manifest_file[] = L"DLuma_RPacks.scr";

typedef struct PackPath {
    WCHAR path[PACK_NATIVE_PATH];
    HANDLE directories[PACK_MAX_PARENT_HANDLES];
    unsigned int count;
} PackPath;

typedef struct RPackBatch {
    char text[DLUMA_PROJECT_RPACK_MAX_MANIFEST];
    DlumaProjectRPackManifest manifest;
} RPackBatch;

static volatile LONG g_busy;
static int g_attempted;
static DlumaDirectoryIdentity g_project;

static void close_path(PackPath* path)
{
    while (path->count) CloseHandle(path->directories[--path->count]);
}

static const WCHAR* dos_path(const WCHAR* path)
{
    if (path[0] == L'\\' && path[1] == L'\\' &&
        path[2] == L'?' && path[3] == L'\\')
        return path + 4;
    return path;
}

static int matches_physical_path(HANDLE file, const WCHAR* path)
{
    WCHAR final_path[PACK_NATIVE_PATH + 4U];
    return dluma_get_final_path_checked(
               file, final_path, DLUMA_ARRAY_COUNT(final_path)) &&
        final_path[0] == L'\\' && final_path[1] == L'\\' &&
        final_path[2] == L'?' && final_path[3] == L'\\' &&
        dluma_wstricmp(final_path + 4, path) == 0;
}

static int hold_directory(PackPath* path)
{
    HANDLE handle;
    BY_HANDLE_FILE_INFORMATION info;
    if (path->count == DLUMA_ARRAY_COUNT(path->directories)) return 0;
    handle = CreateFileW(
        path->path, 0, FILE_SHARE_READ | FILE_SHARE_WRITE, 0, OPEN_EXISTING,
        FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_BACKUP_SEMANTICS, 0);
    if (handle == INVALID_HANDLE_VALUE) return 0;
    if (!GetFileInformationByHandle(handle, &info) ||
        !(info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ||
        (info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) ||
        !matches_physical_path(handle, path->path)) {
        CloseHandle(handle);
        return 0;
    }
    path->directories[path->count++] = handle;
    return 1;
}

/* Hold every lexical directory without delete sharing. Following a link to
 * somewhere else in the project would also change the stock registration key. */
static int hold_project(const DlumaDirectoryIdentity* project, PackPath* path)
{
    const WCHAR* root = project->final_path;
    const WCHAR* part;
    BY_HANDLE_FILE_INFORMATION info;
    size_t length;
    if (root[0] != L'\\' || root[1] != L'\\' ||
        root[2] != L'?' || root[3] != L'\\') return 0;
    root += 4;
    length = wcslen(root);
    if (length < 4 || length >= DLUMA_ARRAY_COUNT(path->path) ||
        root[1] != L':' || root[2] != L'\\' ||
        !((root[0] >= L'A' && root[0] <= L'Z') ||
          (root[0] >= L'a' && root[0] <= L'z'))) return 0;
    for (size_t i = 0; i < length; ++i)
        if (root[i] < 0x20 || root[i] >= 0x7f) return 0;
    memcpy(path->path, root, 3U * sizeof(WCHAR));
    path->path[3] = 0;
    if (!hold_directory(path)) return 0;
    part = root + 3;
    while (*part) {
        const WCHAR* end = part;
        while (*end && *end != L'\\') ++end;
        if (end == part) return 0;
        memcpy(path->path, root, (size_t)(end - root) * sizeof(WCHAR));
        path->path[end - root] = 0;
        if (!hold_directory(path)) return 0;
        part = *end ? end + 1 : end;
    }
    return GetFileInformationByHandle(path->directories[path->count - 1], &info) &&
        info.dwVolumeSerialNumber == project->volume_serial &&
        info.nFileIndexHigh == project->file_index_high &&
        info.nFileIndexLow == project->file_index_low;
}

static HANDLE open_regular(const WCHAR* path, DWORD* error)
{
    HANDLE file;
    BY_HANDLE_FILE_INFORMATION info;
    *error = 0;
    file = CreateFileW(
        path, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING,
        FILE_FLAG_OPEN_REPARSE_POINT, 0);
    if (file == INVALID_HANDLE_VALUE) {
        *error = GetLastError();
        return file;
    }
    if (!GetFileInformationByHandle(file, &info) ||
        info.nNumberOfLinks != 1U ||
        (info.dwFileAttributes &
         (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY)) ||
        !matches_physical_path(file, path)) {
        CloseHandle(file);
        return INVALID_HANDLE_VALUE;
    }
    return file;
}

static HANDLE open_pack(PackPath* path, const char* relative, DWORD* error)
{
    WCHAR segment[DLUMA_PROJECT_RPACK_PATH];
    while (*relative) {
        unsigned int length = 0;
        while (*relative && *relative != '/')
            segment[length++] = (unsigned char)*relative++;
        segment[length] = 0;
        if (!dluma_checked_path_join(
                path->path, DLUMA_ARRAY_COUNT(path->path), path->path, segment))
            break;
        if (!*relative) return open_regular(path->path, error);
        if (!hold_directory(path)) break;
        ++relative;
    }
    *error = 0;
    return INVALID_HANDLE_VALUE;
}

static unsigned long long read_u32(const unsigned char* p)
{
    return (unsigned long long)p[0] | ((unsigned long long)p[1] << 8) |
        ((unsigned long long)p[2] << 16) | ((unsigned long long)p[3] << 24);
}

/* Preliminary RP6L table bounds; the stock loader owns format decoding. */
static int check_header(HANDLE file, ULONGLONG* size)
{
    LARGE_INTEGER length;
    DWORD read = 0;
    unsigned char header[36];
    unsigned long long items, chunks, resources, name_bytes, names, table;
    if (!GetFileSizeEx(file, &length) || length.QuadPart < (LONGLONG)sizeof(header) ||
        (ULONGLONG)length.QuadPart > PACK_MAX_BATCH_BYTES ||
        !ReadFile(file, header, sizeof(header), &read, 0) ||
        read != sizeof(header) || memcmp(header, "RP6L", 4) ||
        read_u32(header + 4) != 1) return 0;
    items = read_u32(header + 12);
    chunks = read_u32(header + 16);
    resources = read_u32(header + 20);
    name_bytes = read_u32(header + 24);
    names = read_u32(header + 28);
    table = 20 * chunks + 16 * items + 12 * resources + name_bytes + 4 * names;
    if (!items || !chunks || chunks > PACK_MAX_CHUNKS ||
        !resources || !name_bytes || names != resources ||
        table > PACK_MAX_TABLE_BYTES ||
        table + sizeof(header) >= (ULONGLONG)length.QuadPart) return 0;
    *size = (ULONGLONG)length.QuadPart;
    return 1;
}

static void record(const char* host, const char* outcome, const char* path)
{
    char detail[DLUMA_PROJECT_RPACK_PATH + 96U];
    detail[0] = 0;
    dluma_str_copy(detail, DLUMA_ARRAY_COUNT(detail), host);
    dluma_str_append(detail, DLUMA_ARRAY_COUNT(detail), " ");
    dluma_str_append(detail, DLUMA_ARRAY_COUNT(detail), outcome);
    if (path) {
        dluma_str_append(detail, DLUMA_ARRAY_COUNT(detail), " ");
        dluma_str_append(detail, DLUMA_ARRAY_COUNT(detail), path);
    }
    dluma_log_pair("INFO", "project_rpack", detail);
}

static const char* stock_status(DlumaProjectPackRegistration status)
{
    switch (status) {
    case DLUMA_PROJECT_PACK_REGISTERED: return "stock_registered";
    case DLUMA_PROJECT_PACK_NAME_IN_USE: return "pack_name_in_use";
    case DLUMA_PROJECT_PACK_UNAVAILABLE: return "stock_loader_unavailable";
    default: return "stock_loader_refused";
    }
}

static unsigned int load_entries(
    const RPackBatch* batch, const PackPath* root, const char* host,
    DlumaProjectRPackOwnerCurrent current, void* context)
{
    unsigned int count = 0;
    ULONGLONG total = 0;
    int owner_valid = 1;
    for (unsigned int i = 0; i < batch->manifest.count; ++i) {
        const DlumaProjectRPackEntry* entry = &batch->manifest.entries[i];
        PackPath path = *root;
        HANDLE file = INVALID_HANDLE_VALUE;
        DWORD error;
        ULONGLONG bytes;
        const char* result;
        if (!owner_valid || !(owner_valid = current(context))) {
            result = "owner_changed";
        } else if ((file = open_pack(&path, entry->path, &error)) ==
                   INVALID_HANDLE_VALUE) {
            result = error == ERROR_FILE_NOT_FOUND ||
                error == ERROR_PATH_NOT_FOUND ? "pack_missing" : "pack_path_refused";
        } else if (!check_header(file, &bytes)) {
            result = "pack_header_refused";
        } else if (bytes > PACK_MAX_BATCH_BYTES - total) {
            result = "pack_batch_size_limit";
        } else if (!(owner_valid = current(context))) {
            result = "owner_changed";
        } else {
            DlumaProjectPackRegistration status =
                dluma_animation_pack_runtime_register_project(path.path, entry->key);
            result = stock_status(status);
            total += bytes;
            if (status == DLUMA_PROJECT_PACK_REGISTERED) ++count;
        }
        if (file != INVALID_HANDLE_VALUE) CloseHandle(file);
        while (path.count > root->count) CloseHandle(path.directories[--path.count]);
        record(host, result, entry->path);
    }
    return count;
}

unsigned int dluma_project_rpacks_load(
    const DlumaDirectoryIdentity* project,
    DlumaProjectRPackOwnerCurrent owner_current,
    void* context,
    const char* host)
{
    PackPath root = {0};
    WCHAR manifest_path[PACK_NATIVE_PATH];
    HANDLE file = INVALID_HANDLE_VALUE;
    RPackBatch* batch = 0;
    DWORD error, read = 0;
    LARGE_INTEGER length;
    unsigned int count = 0;
    DlumaProjectRPackParse parsed;
    if (!project || !owner_current || !host || !owner_current(context) ||
        dluma_atomic_compare_exchange(&g_busy, 1, 0)) return 0;
    if (!hold_project(project, &root) ||
        !dluma_checked_path_join(
            manifest_path, DLUMA_ARRAY_COUNT(manifest_path), root.path, g_manifest_file)) {
        record(host, "project_path_refused", 0);
        goto done;
    }
    file = open_regular(manifest_path, &error);
    if (file == INVALID_HANDLE_VALUE) {
        if (error != ERROR_FILE_NOT_FOUND && error != ERROR_PATH_NOT_FOUND)
            record(host, "manifest_path_refused", 0);
        goto done;
    }
    if (!GetFileSizeEx(file, &length) || length.QuadPart < 0 ||
        length.QuadPart > DLUMA_PROJECT_RPACK_MAX_MANIFEST) {
        record(host, "manifest_size_refused", 0);
        goto done;
    }
    batch = (RPackBatch*)dluma_alloc(sizeof(*batch));
    if (!batch) {
        record(host, "manifest_buffer_unavailable", 0);
        goto done;
    }
    if (!ReadFile(file, batch->text, (DWORD)length.QuadPart, &read, 0) ||
        read != (DWORD)length.QuadPart) {
        record(host, "manifest_read_failed", 0);
        goto done;
    }
    parsed = dluma_project_rpack_parse(batch->text, read, &batch->manifest);
    if (parsed != DLUMA_PROJECT_RPACK_MANIFEST_OK) {
        record(host, parsed == DLUMA_PROJECT_RPACK_NAME_CONFLICT ?
            "manifest_name_conflict" : "manifest_syntax_refused", 0);
        for (unsigned int i = 0; i < batch->manifest.count; ++i) {
            const DlumaProjectRPackEntry* entry = &batch->manifest.entries[i];
            record(host, entry->conflict ? "duplicate_pack_name" :
                "not_attempted_manifest_refused", entry->path);
        }
        goto done;
    }
    if (!batch->manifest.count) goto done;
    if (g_attempted) {
        const char* outcome = dluma_directory_identity_equal(project, &g_project) ?
            "already_processed_reopen_to_reload" : "other_project_reopen_required";
        for (unsigned int i = 0; i < batch->manifest.count; ++i)
            record(host, outcome, batch->manifest.entries[i].path);
        goto done;
    }
    g_project = *project;
    g_attempted = 1;
    count = load_entries(batch, &root, host, owner_current, context);
done:
    if (batch) dluma_free(batch);
    if (file != INVALID_HANDLE_VALUE) CloseHandle(file);
    close_path(&root);
    dluma_atomic_exchange(&g_busy, 0);
    return count;
}
