#ifndef DLUMA_PROJECT_RPACK_MANIFEST_H
#define DLUMA_PROJECT_RPACK_MANIFEST_H

#include <stddef.h>

#define DLUMA_PROJECT_RPACK_LIMIT 32U
#define DLUMA_PROJECT_RPACK_MAX_MANIFEST (32U * 1024U)
#define DLUMA_PROJECT_RPACK_PATH 256U
#define DLUMA_PROJECT_RPACK_KEY 64U
#define DLUMA_PROJECT_RPACK_DEPTH 12U

typedef struct DlumaProjectRPackEntry {
    char path[DLUMA_PROJECT_RPACK_PATH];
    char key[DLUMA_PROJECT_RPACK_KEY];
    unsigned int conflict;
} DlumaProjectRPackEntry;

typedef struct DlumaProjectRPackManifest {
    unsigned int count;
    unsigned int conflict;
    DlumaProjectRPackEntry entries[DLUMA_PROJECT_RPACK_LIMIT];
} DlumaProjectRPackManifest;

typedef enum DlumaProjectRPackParse {
    DLUMA_PROJECT_RPACK_MANIFEST_OK,
    DLUMA_PROJECT_RPACK_BAD_MANIFEST,
    DLUMA_PROJECT_RPACK_NAME_CONFLICT
} DlumaProjectRPackParse;

/* Names are compared without directory, case, .rpack and terminal _pc. */
int dluma_project_rpack_name_key(
    const char* path, char key[DLUMA_PROJECT_RPACK_KEY]);
DlumaProjectRPackParse dluma_project_rpack_parse(
    const char* bytes, size_t length, DlumaProjectRPackManifest* manifest);

#endif
