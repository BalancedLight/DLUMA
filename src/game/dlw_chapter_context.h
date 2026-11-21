#ifndef DLUMA_CHAPTER_CONTEXT_H
#define DLUMA_CHAPTER_CONTEXT_H
#include "../dlw_common.h"
#include "../core/dlw_chapter_core.h"
#include "dlw_checkpoint_store.h"
#define DLUMA_CHAPTER_MAX_XML 128U
#define DLUMA_CHAPTER_MAX_INVOKE (1024U*1024U)
#define DLUMA_CHAPTER_MAX_XML_BYTES (16U*1024U*1024U)
#define DLUMA_CHAPTER_MAX_TOTAL (64U*1024U*1024U)
typedef struct DlumaChapterContext {
    DlumaCheckpointIdentity identity;
    DlumaChapterStages stages;
    WCHAR project_root[DLUMA_MAX_WPATH];
    unsigned int generation;
} DlumaChapterContext;
typedef struct DlumaChapterProof { HANDLE files[1U+DLUMA_CHAPTER_MAX_XML]; unsigned count; } DlumaChapterProof;
int dluma_chapter_context_prepare(const WCHAR *,const char *,unsigned int,DlumaChapterContext *);
int dluma_chapter_context_prepare_held(const WCHAR *,const char *,unsigned int,DlumaChapterContext *,DlumaChapterProof *);
void dluma_chapter_context_release_proof(DlumaChapterProof *);
#endif
