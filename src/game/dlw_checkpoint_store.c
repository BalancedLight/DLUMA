#include "dlw_checkpoint_store.h"
#include "../dlw_common.h"
#include <string.h>

#define CHECKPOINT_VERSION 1U
#define CHECKPOINT_HEADER_SIZE 20U
#define CHECKPOINT_FIELDS_SIZE (4U * DLUMA_CHECKPOINT_NAME_CAPACITY + DLUMA_CHECKPOINT_SLOT_CAPACITY + 32U)
#define CHECKPOINT_BODY_SIZE (CHECKPOINT_HEADER_SIZE + CHECKPOINT_FIELDS_SIZE)
#define CHECKPOINT_DISK_SIZE (CHECKPOINT_BODY_SIZE + 32U)
#define CHECKPOINT_UTF8_STRICT 0x00000008UL
#define CHECKPOINT_ERROR_FILE_EXISTS 80UL
#define CHECKPOINT_ERROR_ALREADY_EXISTS 183UL
#define CHECKPOINT_ERROR_SHARING_VIOLATION 32UL

static volatile LONG g_checkpoint_temp_sequence;

static int regular_single_link(HANDLE file)
{
    BY_HANDLE_FILE_INFORMATION info;
    memset(&info, 0, sizeof(info));
    return GetFileInformationByHandle(file, &info) &&
        !(info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) &&
        info.nNumberOfLinks == 1U;
}

static void put32(unsigned char *p, uint32_t n)
{ unsigned i; for (i = 0; i < 4; ++i) p[i] = (unsigned char)(n >> (8U * i)); }
static uint32_t get32(const unsigned char *p)
{ unsigned i; uint32_t n = 0; for (i = 0; i < 4; ++i) n |= (uint32_t)p[i] << (8U * i); return n; }
static void put64(unsigned char *p, uint64_t n)
{ unsigned i; for (i = 0; i < 8; ++i) p[i] = (unsigned char)(n >> (8U * i)); }
static uint64_t get64(const unsigned char *p)
{ unsigned i; uint64_t n = 0; for (i = 0; i < 8; ++i) n |= (uint64_t)p[i] << (8U * i); return n; }

static int valid_name(const char *s, size_t capacity, int optional)
{
    const char *end; size_t n, i;
    if (!s || !(end = (const char*)memchr(s, 0, capacity))) return 0;
    n = (size_t)(end - s);
    if (!n) return optional;
    for (i = 0; i < n; ++i)
        if ((unsigned char)s[i] < 0x20U || (unsigned char)s[i] == 0x7fU) return 0;
    return MultiByteToWideChar(CP_UTF8, CHECKPOINT_UTF8_STRICT, s, (int)n, 0, 0) > 0;
}

static int valid_identity(const DlumaCheckpointIdentity *id)
{
    unsigned int i, nonzero = 0;
    if (!id || !valid_name(id->project, sizeof(id->project), 0) ||
        !valid_name(id->map, sizeof(id->map), 0) ||
        !valid_name(id->slot, sizeof(id->slot), 0)) return 0;
    for (i = 0; i < sizeof(id->content_revision); ++i) nonzero |= id->content_revision[i];
    return nonzero != 0;
}

static int valid_record(const DlumaCheckpointRecord *r)
{
    return r && r->revision && valid_identity(&r->identity) &&
        valid_name(r->checkpoint, sizeof(r->checkpoint), 0) &&
        valid_name(r->chapter, sizeof(r->chapter), 1);
}

static void copy_field(unsigned char *out, const char *value, size_t size)
{ size_t n = strlen(value); memset(out, 0, size); memcpy(out, value, n); }

static void pack(const DlumaCheckpointRecord *r, unsigned char *data)
{
    size_t p = CHECKPOINT_HEADER_SIZE; DlumaSha256Context sha;
    memset(data, 0, CHECKPOINT_DISK_SIZE);
    memcpy(data, "DLCPBOOK", 8); put32(data + 8, CHECKPOINT_VERSION); put64(data + 12, r->revision);
    copy_field(data + p, r->identity.project, sizeof(r->identity.project)); p += sizeof(r->identity.project);
    copy_field(data + p, r->identity.map, sizeof(r->identity.map)); p += sizeof(r->identity.map);
    copy_field(data + p, r->identity.slot, sizeof(r->identity.slot)); p += sizeof(r->identity.slot);
    memcpy(data + p, r->identity.content_revision, 32); p += 32;
    copy_field(data + p, r->checkpoint, sizeof(r->checkpoint)); p += sizeof(r->checkpoint);
    copy_field(data + p, r->chapter, sizeof(r->chapter));
    dluma_sha256_init(&sha); dluma_sha256_update(&sha, data, CHECKPOINT_BODY_SIZE);
    dluma_sha256_final(&sha, data + CHECKPOINT_BODY_SIZE);
}

static DlumaCheckpointResult unpack(const unsigned char *data,
    const DlumaCheckpointIdentity *expected, DlumaCheckpointRecord *out)
{
    unsigned char digest[32], canonical[CHECKPOINT_DISK_SIZE];
    DlumaSha256Context sha; DlumaCheckpointRecord r; size_t p = CHECKPOINT_HEADER_SIZE;
    dluma_sha256_init(&sha); dluma_sha256_update(&sha, data, CHECKPOINT_BODY_SIZE); dluma_sha256_final(&sha, digest);
    if (memcmp(data, "DLCPBOOK", 8) || memcmp(digest, data + CHECKPOINT_BODY_SIZE, 32)) return DLUMA_CHECKPOINT_CORRUPT;
    if (get32(data + 8) != CHECKPOINT_VERSION) return DLUMA_CHECKPOINT_INCOMPATIBLE;
    memset(&r, 0, sizeof(r)); r.revision = get64(data + 12);
    memcpy(r.identity.project, data + p, sizeof(r.identity.project)); p += sizeof(r.identity.project);
    memcpy(r.identity.map, data + p, sizeof(r.identity.map)); p += sizeof(r.identity.map);
    memcpy(r.identity.slot, data + p, sizeof(r.identity.slot)); p += sizeof(r.identity.slot);
    memcpy(r.identity.content_revision, data + p, 32); p += 32;
    memcpy(r.checkpoint, data + p, sizeof(r.checkpoint)); p += sizeof(r.checkpoint);
    memcpy(r.chapter, data + p, sizeof(r.chapter));
    if (!valid_record(&r)) return DLUMA_CHECKPOINT_CORRUPT;
    pack(&r, canonical);
    if (memcmp(data, canonical, CHECKPOINT_DISK_SIZE)) return DLUMA_CHECKPOINT_CORRUPT;
    if (strcmp(r.identity.project, expected->project) || strcmp(r.identity.map, expected->map) ||
        strcmp(r.identity.slot, expected->slot)) return DLUMA_CHECKPOINT_IDENTITY_MISMATCH;
    if (memcmp(r.identity.content_revision, expected->content_revision, 32)) return DLUMA_CHECKPOINT_INCOMPATIBLE;
    *out = r; return DLUMA_CHECKPOINT_OK;
}

static DlumaCheckpointResult load_unlocked(const wchar_t *path,
    const DlumaCheckpointIdentity *expected, DlumaCheckpointRecord *out)
{
    HANDLE f; DWORD read = 0; LARGE_INTEGER size; unsigned char data[CHECKPOINT_DISK_SIZE];
    DlumaCheckpointRecord loaded = {0};
    DlumaCheckpointResult result = DLUMA_CHECKPOINT_IO_ERROR;
    if (!path || !*path || !out || !valid_identity(expected)) return DLUMA_CHECKPOINT_INVALID;
    f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING,
                    FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT, 0);
    if (f == INVALID_HANDLE_VALUE) {
        DWORD error = GetLastError();
        return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND ? DLUMA_CHECKPOINT_NOT_FOUND : DLUMA_CHECKPOINT_IO_ERROR;
    }
    if (regular_single_link(f) && GetFileSizeEx(f, &size)) {
        if (size.QuadPart != CHECKPOINT_DISK_SIZE) result = DLUMA_CHECKPOINT_CORRUPT;
        else if (ReadFile(f, data, sizeof(data), &read, 0) && read == sizeof(data)) result = unpack(data, expected, &loaded);
    }
    if (!CloseHandle(f)) return DLUMA_CHECKPOINT_IO_ERROR;
    if (result == DLUMA_CHECKPOINT_OK) *out = loaded;
    return result;
}

static int path_with_suffix(const wchar_t *path, const wchar_t *suffix, WCHAR *out, size_t capacity)
{
    size_t n = 0, s = 0;
    if (!path || !suffix || !out) return 0;
    while (n < capacity && path[n]) ++n;
    while (s < capacity && suffix[s]) ++s;
    if (!n || n == capacity || s == capacity || n + s >= capacity) return 0;
    memcpy(out, path, n * sizeof(WCHAR)); memcpy(out + n, suffix, (s + 1U) * sizeof(WCHAR));
    return 1;
}

static DlumaCheckpointResult lock_slot(const wchar_t *path, HANDLE *out)
{
    WCHAR lock_path[DLUMA_MAX_WPATH]; DWORD error;
    if (!out || !path_with_suffix(path, L".lock", lock_path, DLUMA_ARRAY_COUNT(lock_path)))
        return DLUMA_CHECKPOINT_INVALID;
    *out = CreateFileW(lock_path, GENERIC_READ | GENERIC_WRITE, 0, 0, OPEN_ALWAYS,
                       FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT, 0);
    if (*out != INVALID_HANDLE_VALUE) {
        if (regular_single_link(*out)) return DLUMA_CHECKPOINT_OK;
        CloseHandle(*out); *out = INVALID_HANDLE_VALUE;
        return DLUMA_CHECKPOINT_IO_ERROR;
    }
    error = GetLastError();
    return error == CHECKPOINT_ERROR_SHARING_VIOLATION ? DLUMA_CHECKPOINT_CONFLICT : DLUMA_CHECKPOINT_IO_ERROR;
}

DlumaCheckpointResult dluma_checkpoint_load(const wchar_t *path,
    const DlumaCheckpointIdentity *expected, DlumaCheckpointRecord *out)
{
    HANDLE lock; DlumaCheckpointRecord loaded = {0}; DlumaCheckpointResult result;
    if (!out || !valid_identity(expected)) return DLUMA_CHECKPOINT_INVALID;
    result = lock_slot(path, &lock);
    if (result != DLUMA_CHECKPOINT_OK) return result;
    result = load_unlocked(path, expected, &loaded);
    if (!CloseHandle(lock)) return DLUMA_CHECKPOINT_IO_ERROR;
    if (result == DLUMA_CHECKPOINT_OK) *out = loaded;
    return result;
}

static size_t decimal(WCHAR *out, uint32_t value)
{
    WCHAR reversed[10]; size_t n = 0, i;
    do { reversed[n++] = (WCHAR)(L'0' + value % 10U); value /= 10U; } while (value);
    for (i = 0; i < n; ++i) out[i] = reversed[n - i - 1U];
    return n;
}

static DlumaCheckpointResult publish(const wchar_t *path, const DlumaCheckpointRecord *r, int replace)
{
    WCHAR temp[DLUMA_MAX_WPATH], suffix[40]; unsigned char data[CHECKPOINT_DISK_SIZE];
    HANDLE f = INVALID_HANDLE_VALUE; DWORD written = 0, error; size_t n; unsigned attempt; int ok;
    if (!path || !valid_record(r)) return DLUMA_CHECKPOINT_INVALID;
    pack(r, data);
    for (attempt = 0; attempt < 16U; ++attempt) {
        memcpy(suffix, L".tmp.", 5U * sizeof(WCHAR)); n = 5;
        n += decimal(suffix + n, GetCurrentProcessId()); suffix[n++] = L'.';
        n += decimal(suffix + n, (uint32_t)dluma_atomic_increment(&g_checkpoint_temp_sequence)); suffix[n] = 0;
        if (!path_with_suffix(path, suffix, temp, DLUMA_ARRAY_COUNT(temp))) return DLUMA_CHECKPOINT_INVALID;
        f = CreateFileW(temp, GENERIC_WRITE, 0, 0, CREATE_NEW,
                        FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT, 0);
        if (f != INVALID_HANDLE_VALUE) break;
        error = GetLastError();
        if (error != CHECKPOINT_ERROR_FILE_EXISTS && error != CHECKPOINT_ERROR_ALREADY_EXISTS) break;
    }
    if (f == INVALID_HANDLE_VALUE) return DLUMA_CHECKPOINT_IO_ERROR;
    ok = regular_single_link(f) && WriteFile(f, data, sizeof(data), &written, 0) && written == sizeof(data) && FlushFileBuffers(f);
    if (!CloseHandle(f)) ok = 0;
    if (ok && !MoveFileExW(temp, path, MOVEFILE_WRITE_THROUGH | (replace ? MOVEFILE_REPLACE_EXISTING : 0))) {
        error = GetLastError(); DeleteFileW(temp);
        return !replace && (error == CHECKPOINT_ERROR_FILE_EXISTS || error == CHECKPOINT_ERROR_ALREADY_EXISTS)
            ? DLUMA_CHECKPOINT_CONFLICT : DLUMA_CHECKPOINT_IO_ERROR;
    }
    if (!ok) { DeleteFileW(temp); return DLUMA_CHECKPOINT_IO_ERROR; }
    return DLUMA_CHECKPOINT_OK;
}

DlumaCheckpointResult dluma_checkpoint_create(const wchar_t *path, const DlumaCheckpointRecord *r)
{
    HANDLE lock; DlumaCheckpointResult result;
    if (!valid_record(r) || r->revision != 1) return DLUMA_CHECKPOINT_INVALID;
    result = lock_slot(path, &lock);
    if (result != DLUMA_CHECKPOINT_OK) return result;
    result = publish(path, r, 0);
    if (!CloseHandle(lock)) return DLUMA_CHECKPOINT_IO_ERROR;
    return result;
}

DlumaCheckpointResult dluma_checkpoint_update(const wchar_t *path,
    uint64_t previous_revision, const DlumaCheckpointRecord *r)
{
    HANDLE lock; DlumaCheckpointRecord old; DlumaCheckpointResult result;
    if (!valid_record(r) || !previous_revision || previous_revision == UINT64_MAX ||
        r->revision != previous_revision + 1U) return DLUMA_CHECKPOINT_INVALID;
    result = lock_slot(path, &lock);
    if (result != DLUMA_CHECKPOINT_OK) return result;
    result = load_unlocked(path, &r->identity, &old);
    if (result == DLUMA_CHECKPOINT_OK)
        result = old.revision == previous_revision ? publish(path, r, 1) : DLUMA_CHECKPOINT_CONFLICT;
    if (!CloseHandle(lock)) return DLUMA_CHECKPOINT_IO_ERROR;
    return result;
}
