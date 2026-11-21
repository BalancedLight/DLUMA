#ifndef DLUMA_RESIDENT_IMAGE_PAGE_H
#define DLUMA_RESIDENT_IMAGE_PAGE_H

#include "dlw_win32.h"

/* Win32 PSAPI_WORKING_SET_EX_INFORMATION, represented using the no-CRT
 * Win64 declarations. The low word of VirtualAttributes is defined by
 * PSAPI_WORKING_SET_EX_BLOCK when its Valid bit is set. */
typedef struct DlumaWorkingSetPage {
    const void* address;
    ULONG_PTR attributes;
} DlumaWorkingSetPage;

__declspec(dllimport) BOOL WINAPI K32QueryWorkingSetEx(
    HANDLE process, void* information, DWORD bytes);

/* Caller has established membership in a loaded image. Never retain page
 * information. Restrict this shortcut to one ordinary resident shared page.
 * Zero asks the caller to perform its existing full region validation. */
static __inline DWORD dluma_resident_image_page_protection(
    const void* address, SIZE_T bytes)
{
    DlumaWorkingSetPage page;
    const SIZE_T page_offset = (ULONG_PTR)address & 4095U;
    const ULONG_PTR valid_shared = 1U | (1U << 15);
    const ULONG_PTR exceptional = (1U << 22) | (1U << 23) | (1U << 31);
    if (!address || !bytes || bytes > 4096U - page_offset) return 0;
    page.address = address;
    page.attributes = 0;
    if (!K32QueryWorkingSetEx(GetCurrentProcess(), &page, (DWORD)sizeof(page)) ||
        (page.attributes & valid_shared) != valid_shared ||
        (page.attributes & exceptional))
        return 0;
    return (DWORD)((page.attributes >> 4) & 0x7ffU);
}

#endif
