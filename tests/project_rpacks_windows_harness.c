#include "../src/dlw_project_rpacks.h"
#include "../src/core/dlw_project_rpack_manifest.h"
#include "../src/dlw_animation_pack_runtime.h"
#include "../src/dlw_log.h"

#include <stdio.h>
#include <string.h>

DlumaRuntime g_dluma;
static unsigned int calls;
static int refuse_first;
static int current = 1;
static int owner_lost;
void dluma_log_pair(const char* level, const char* label, const char* value)
{
    (void)level;
    (void)label;
    puts(value);
}

DlumaProjectPackRegistration dluma_animation_pack_runtime_register_project(
    const WCHAR* path, const char* key)
{
    char native[1024];
    if (!current || !dluma_wide_to_utf8(path, native, sizeof(native)) ||
        !strstr(native, "\\data\\")) return DLUMA_PROJECT_PACK_REFUSED;
    printf("load %s\n", key);
    ++calls;
    if (owner_lost) current = 0;
    return refuse_first && calls == 1 ? DLUMA_PROJECT_PACK_REFUSED :
        DLUMA_PROJECT_PACK_REGISTERED;
}

static int owns(void* context)
{
    (void)context;
    return current;
}

static int print_manifest(const WCHAR* path)
{
    static char text[DLUMA_PROJECT_RPACK_MAX_MANIFEST + 1U];
    DlumaProjectRPackManifest manifest;
    FILE* file = 0;
    size_t count;
    if (_wfopen_s(&file, path, L"rb") || !file) return 2;
    count = fread(text, 1, sizeof(text), file);
    if (ferror(file)) {
        fclose(file);
        return 2;
    }
    fclose(file);
    if (dluma_project_rpack_parse(text, count, &manifest) !=
        DLUMA_PROJECT_RPACK_MANIFEST_OK) return 3;
    for (unsigned int i = 0; i < manifest.count; ++i)
        printf("%s\t%s\n", manifest.entries[i].key, manifest.entries[i].path);
    return 0;
}

int wmain(int argc, WCHAR** argv)
{
    DlumaDirectoryIdentity root;
    unsigned int count;
    if (argc == 2) return print_manifest(argv[1]);
    if (argc < 3 || !dluma_open_directory_identity(argv[1], &root)) return 1;
    if (argc == 4 && dluma_wstricmp(argv[2], L"recent-scope") == 0) {
        printf("recent_scope %d\n", dluma_project_recent_map_matches(&root, argv[3], "example"));
        return 0;
    }
    refuse_first = dluma_wstricmp(argv[2], L"refuse-first") == 0;
    owner_lost = dluma_wstricmp(argv[2], L"owner-lost") == 0;
    if (dluma_wstricmp(argv[2], L"unselected") == 0) current = 0;
    count = dluma_project_rpacks_load(&root, owns, 0, "fixture");
    printf("count %u calls %u\n", count, calls);
    if (dluma_wstricmp(argv[2], L"first-open-reopen") == 0) {
        count = dluma_project_rpacks_load(&root, owns, 0, "refresh");
        printf("refresh result %u calls %u\n", count, calls);
        if (!dluma_open_directory_identity(argv[1], &root)) return 2;
        count = dluma_project_rpacks_load(&root, owns, 0, "reopen");
        printf("reopen result %u calls %u\n", count, calls);
    } else {
        (void)dluma_project_rpacks_load(&root, owns, 0, "fixture");
    }
    if (argc == 4) {
        if (!dluma_open_directory_identity(argv[3], &root)) return 2;
        (void)dluma_project_rpacks_load(&root, owns, 0, "fixture");
    }
    printf("final calls %u\n", calls);
    return 0;
}
