#ifndef DLW_PAUSE_XUI_H
#define DLW_PAUSE_XUI_H
#include <stdint.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Pure derived-copy transformation. Does not write files or call game code.
 * Result:1 changed,2 already augmented,0 unsupported/malformed/allocation failure.
 * On1/2, caller owns a HeapAlloc buffer; release with dluma_pause_xui_free.
 * Optional anchor_path is slash-separated exact object ID ancestry. */
int dluma_pause_xui_augment(const void*,uint32_t,const wchar_t* anchor_path,void**,uint32_t*);
int dluma_pause_options_xui_augment(const void*,uint32_t,void**,uint32_t*);
void dluma_pause_xui_free(void*);
#ifdef __cplusplus
}
#endif
#endif
