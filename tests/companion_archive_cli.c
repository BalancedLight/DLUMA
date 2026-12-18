/* Offline CLI for the production companion archive parser. No engine mount. */
#include "../src/dlw_companion_archive.c"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

DlumaRuntime g_dluma;

static void unexpected(const char* name)
{
    fprintf(stderr, "Unexpected non-parser dependency: %s\n", name);
    abort();
}

void* dluma_alloc(SIZE_T size) { return malloc(size ? size : 1U); }
void dluma_free(void* value) { free(value); }

int dluma_stricmp(const char* left, const char* right)
{
    while (*left && ((*left >= 'A' && *left <= 'Z' ? *left + 32 : *left) ==
                     (*right >= 'A' && *right <= 'Z' ? *right + 32 : *right))) {
        ++left;
        ++right;
    }
    return (*left >= 'A' && *left <= 'Z' ? *left + 32 : *left) -
           (*right >= 'A' && *right <= 'Z' ? *right + 32 : *right);
}

int dluma_wstricmp(const WCHAR* left, const WCHAR* right)
{
    WCHAR a, b;
    do {
        a = *left++;
        b = *right++;
        if (a >= L'A' && a <= L'Z') a = (WCHAR)(a + (L'a' - L'A'));
        if (b >= L'A' && b <= L'Z') b = (WCHAR)(b + (L'a' - L'A'));
        if (a != b) return a < b ? -1 : 1;
    } while (a);
    return 0;
}

void dluma_str_copy(char* dst, unsigned int cap, const char* src)
{
    unsigned int i = 0;
    if (!dst || !cap) return;
    if (src) while (src[i] && i + 1U < cap) { dst[i] = src[i]; ++i; }
    dst[i] = 0;
}

void dluma_wstr_copy(WCHAR* dst, unsigned int cap, const WCHAR* src)
{
    unsigned int i = 0;
    if (!dst || !cap) return;
    if (src) while (src[i] && i + 1U < cap) { dst[i] = src[i]; ++i; }
    dst[i] = 0;
}

int dluma_utf8_to_wide(const char* src, WCHAR* dst, unsigned int cap)
{
    return MultiByteToWideChar(CP_UTF8, 0, src, -1, dst, (int)cap) > 0;
}

int dluma_wide_to_utf8(const WCHAR* src, char* dst, unsigned int cap)
{
    return WideCharToMultiByte(CP_UTF8, 0, src, -1, dst, (int)cap, 0, 0) > 0;
}

unsigned int dluma_u64_to_text(ULONGLONG value, char* out, unsigned int capacity)
{ (void)value; (void)out; (void)capacity; unexpected(__func__); return 0; }
int dluma_is_readable(const void* value, SIZE_T size)
{ (void)value; (void)size; unexpected(__func__); return 0; }
void dluma_log_pair(const char* level, const char* label, const char* value)
{ (void)level; (void)label; (void)value; unexpected(__func__); }
int dluma_native_mod_config_parse_json(const char* bytes, unsigned int size,
    DlumaLuaConfigSchema* schema, char* diagnostic, unsigned int capacity)
{ (void)bytes; (void)size; (void)schema; (void)diagnostic; (void)capacity;
  unexpected(__func__); return 0; }
int dluma_process_lifetime_source_register(
    const DlumaProcessLifetimeSourceRecord* record, unsigned int* index)
{ (void)record; (void)index; unexpected(__func__); return 0; }
int dluma_process_lifetime_sources_snapshot(DlumaProcessLifetimeSourceSnapshot* snapshot)
{ (void)snapshot; unexpected(__func__); return 0; }

static int is_absolute(const WCHAR* path)
{
    return path && ((path[0] && path[1] == L':' && (path[2] == L'\\' || path[2] == L'/')) ||
                    (path[0] == L'\\' && path[1] == L'\\'));
}

static int canonical_file(const WCHAR* path, WCHAR* output, unsigned int capacity)
{
    HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT, 0);
    int result;
    if (file == INVALID_HANDLE_VALUE) return 0;
    result = dluma_get_final_path_checked(file, output, capacity);
    CloseHandle(file);
    return result;
}

/* Arguments are PAK, internal audio manifest path, optional cue count, then
 * optional bank/cue=milliseconds assertions covering the whole catalog. */
int wmain(int argc, WCHAR** argv)
{
    WCHAR canonical[DLUMA_MAX_WPATH];
    char manifest[DLUMA_COMPANION_ARCHIVE_MAX_NAME];
    DlumaCompanionArchiveSnapshot* snapshot = 0;
    DlumaCompanionArchiveSnapshot* original = 0;
    DlumaCompanionArchive* pack = 0;
    unsigned int bank_index, cue_index, total = 0;
    int result = 1, original_ok, locked = 0;
    if (argc < 3 || !is_absolute(argv[1]) ||
        !dluma_wide_to_utf8(argv[2], manifest, sizeof(manifest))) {
        fprintf(stderr, "Usage: companion_archive_cli <absolute-pak> <manifest-path> "
            "[cue-count [bank/cue=milliseconds ...]]\n");
        return 2;
    }
    if (!canonical_file(argv[1], canonical, DLUMA_ARRAY_COUNT(canonical))) {
        fprintf(stderr, "Cannot open the supplied archive.\n");
        return 1;
    }
    snapshot = (DlumaCompanionArchiveSnapshot*)calloc(1, sizeof(*snapshot));
    original = (DlumaCompanionArchiveSnapshot*)calloc(1, sizeof(*original));
    pack = (DlumaCompanionArchive*)calloc(1, sizeof(*pack));
    if (!snapshot || !original || !pack) goto done;
    original_ok = dluma_companion_archive_discover_file(argv[1], manifest, original);
    printf("supplied_path_discovery=%s", original_ok ? "accepted" : "rejected");
    if (!original_ok) printf(" (%s)", original->error);
    putchar('\n');
    if (!dluma_companion_archive_discover_file(canonical, manifest, snapshot)) {
        fprintf(stderr, "Canonical discovery failed: %s\n", snapshot->error);
        goto done;
    }
    if (!dluma_companion_archive_lock(snapshot, pack)) {
        fprintf(stderr, "Archive lock or manifest reconciliation failed.\n");
        goto done;
    }
    locked = 1;
    if (!pack->validated || pack->mounted || pack->source_registered ||
        pack->source_object || !pack->audio_catalog.valid || !pack->audio_catalog.bank_count) {
        fprintf(stderr, "Unexpected archive or mount state.\n");
        goto done;
    }
    printf("archive_sha256=%s banks=%u entries=%u\n", snapshot->sha256,
        pack->audio_catalog.bank_count, pack->entry_count);
    for (bank_index = 0; bank_index < pack->audio_catalog.bank_count; ++bank_index) {
        const DlumaCompanionArchiveAudioManifest* bank = &pack->audio_catalog.banks[bank_index];
        if (!bank->valid || !dluma_companion_archive_manifest_bank_matches(pack, bank->bank_identifier))
            goto done;
        printf("bank=%s route=%s entry=%s cues=%u\n", bank->bank_identifier,
            bank->route, bank->bank_path, bank->cue_count);
        for (cue_index = 0; cue_index < bank->cue_count; ++cue_index) {
            DWORD duration = 0;
            const DlumaCompanionArchiveCue* cue = &bank->cues[cue_index];
            if (!dluma_companion_archive_manifest_has_cue(pack, bank->bank_identifier, cue->name,
                    &duration) || duration != cue->duration_ms || !duration)
                goto done;
            printf("cue=%s/%s duration_ms=%lu\n", bank->bank_identifier, cue->name,
                (unsigned long)duration);
            ++total;
        }
    }
    if (argc >= 4) {
        WCHAR* end = 0;
        unsigned long count = wcstoul(argv[3], &end, 10);
        if (!argv[3][0] || !end || *end || count != total ||
            (argc > 4 && (unsigned long)(argc - 4) != count)) {
            fprintf(stderr, "Expected cue count does not match.\n");
            goto done;
        }
        for (int i = 4; i < argc; ++i) {
            char spec[512], *slash, *equals, *tail;
            unsigned long duration;
            DWORD found = 0;
            WCHAR* expected_end = wcsrchr(argv[i], L'=');
            for (int previous = 4; previous < i; ++previous) {
                WCHAR* previous_end = wcsrchr(argv[previous], L'=');
                if (expected_end && previous_end &&
                    expected_end - argv[i] == previous_end - argv[previous] &&
                    wcsncmp(argv[i], argv[previous], (SIZE_T)(expected_end - argv[i])) == 0) {
                    fprintf(stderr, "Duplicate cue assertion: %ls\n", argv[i]);
                    goto done;
                }
            }
            if (!dluma_wide_to_utf8(argv[i], spec, sizeof(spec))) goto done;
            slash = strchr(spec, '/');
            equals = strrchr(spec, '=');
            if (!slash || !equals || slash == spec || equals <= slash + 1 ||
                !equals[1] || strchr(slash + 1, '/')) goto done;
            *slash = 0;
            *equals = 0;
            duration = strtoul(equals + 1, &tail, 10);
            if (*tail || !duration ||
                !dluma_companion_archive_manifest_has_cue(pack, spec, slash + 1, &found) ||
                found != (DWORD)duration) {
                fprintf(stderr, "Cue assertion failed: %ls\n", argv[i]);
                goto done;
            }
        }
    }
    printf("validated_cues=%u mounted=0\n", total);
    result = 0;
done:
    if (locked) dluma_companion_archive_close(pack);
    free(pack);
    free(original);
    free(snapshot);
    return result;
}
