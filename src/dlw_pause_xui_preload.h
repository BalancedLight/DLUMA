#ifndef DLW_PAUSE_XUI_PRELOAD_H
#define DLW_PAUSE_XUI_PRELOAD_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Reader returns an owned process-heap byte buffer of the effective VFS source.
 * Logical input stays unchanged; output is only the current XML parser input.
 * Cache holds at most32 immutable,read-pinned derived files per process. */
typedef int (*DlumaPauseReadSource)(void*,const char*,void**,uint32_t*);
/* Evidence of derivation only, not permission to relabel a native source. */
typedef struct DlumaPauseDerivation {uint32_t source_bytes,derived_bytes;char source_sha256[65],derived_sha256[65];} DlumaPauseDerivation;
int dluma_pause_xui_prepare_with_receipt(const char*,DlumaPauseReadSource,void*,char*,uint32_t,DlumaPauseDerivation*);
int dluma_pause_xui_prepare(const char*,DlumaPauseReadSource,void*,char*,uint32_t);
#ifdef __cplusplus
}
#endif
#endif
