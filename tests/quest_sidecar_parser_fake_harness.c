#include "../src/dlw_quest_phase_runtime.c"
#include <stdio.h>
#include <stdlib.h>

int wmain(int argc, wchar_t** argv)
{
    FILE* file = 0;
    long length;
    BYTE* bytes;
    unsigned int size, count = 0, loaded = 0;
    DlumaQuestSidecarHeader header;
    DlumaQuestPhaseBindingSnapshot bindings[16];
    DlumaHandoffSidecarRecord inventory;
    DlumaDirectoryIdentity root;
    int head, full, owned, inventoried, loaded_ok;
    if (argc != 3 || _wfopen_s(&file, argv[2], L"rb") || !file) return 2;
    if (fseek(file, 0, SEEK_END) || (length = ftell(file)) <= 0 ||
        fseek(file, 0, SEEK_SET)) { fclose(file); return 3; }
    size = (unsigned int)length;
    bytes = malloc(size);
    if (!bytes || fread(bytes, 1, size, file) != size) { fclose(file); return 4; }
    fclose(file);
    head = dluma_quest_parse_sidecar_header(bytes, size, &header);
    full = dluma_quest_parse_sidecar_full(bytes, size, &header, bindings,
                                         DLUMA_ARRAY_COUNT(bindings), &count);
    owned = dluma_quest_phase_sidecar_is_loader_owned(argv[2], argv[1]);
    if (!dluma_open_directory_identity(argv[1], &root)) return 5;
    inventoried = dluma_quest_inventory_one(argv[2], root.final_path, &inventory);
    loaded_ok = dluma_quest_load_bindings_one(argv[2], root.final_path, bindings,
                                              DLUMA_ARRAY_COUNT(bindings), &loaded);
    printf("header=%d full=%d owned=%d inventory=%d load=%d count=%u\n",
        head, full, owned, inventoried, loaded_ok, loaded);
    free(bytes);
    return 0;
}
