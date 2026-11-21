#define WIN32_LEAN_AND_MEAN 1
#include <windows.h>
#include <cassert>
#include <cstdio>
#include "../src/game/dlw_xui_document_native.h"
#include "../src/game/dlw_xui_document_sources.h"

static unsigned attempts, native_checks, native_rebuilds;
extern "C" DlumaXuiDocumentRebuildResult dluma_xui_document_native_verify(void*,const DlumaXuiDocumentIdentity*,const DlumaXuiDocumentSource*,const DlumaXuiDocumentSnapshot*)
{assert(false);return DLUMA_XUI_DOCUMENT_REBUILD_ENTERED_FAILURE;}
extern "C" int dluma_xui_document_native_prepare_restore(void*,const DlumaXuiDocumentIdentity*,DlumaXuiDocumentSnapshot*)
{assert(false);return 0;}
static HANDLE WINAPI FailCreateThread(LPSECURITY_ATTRIBUTES, SIZE_T,
    LPTHREAD_START_ROUTINE, LPVOID, DWORD, LPDWORD)
{
    ++attempts;
    SetLastError(ERROR_NOT_ENOUGH_MEMORY);
    return nullptr;
}
#define CreateThread FailCreateThread
#include "../src/game/dlw_xui_document_service.cpp"
#undef CreateThread

extern "C" int dluma_xui_document_native_ready(void) { return 1; }
extern "C" int dluma_xui_document_native_configured(void) { return 1; }
extern "C" int dluma_xui_document_native_bind(const DlumaXuiDocumentIdentity*) { return 1; }
extern "C" int dluma_xui_document_native_current(void*, const DlumaXuiDocumentIdentity*)
{ ++native_checks; return 1; }
extern "C" int dluma_xui_document_native_snapshot(void*, DlumaXuiDocumentSnapshot*)
{ assert(false); return 0; }
extern "C" DlumaXuiDocumentRebuildResult dluma_xui_document_native_rebuild(void*,
    const DlumaXuiDocumentIdentity*, const DlumaXuiDocumentSource*, const DlumaXuiDocumentSnapshot*)
{ ++native_rebuilds; assert(false); return DLUMA_XUI_DOCUMENT_REBUILD_REFUSED; }
extern "C" int dluma_xui_document_source_acquire(void*, const char*, DlumaXuiDocumentSource*)
{ assert(false); return 0; }
extern "C" int dluma_xui_document_source_compatible(void*, const DlumaXuiDocumentSource*, const DlumaXuiDocumentSource*)
{ assert(false); return 0; }
extern "C" int dluma_xui_document_source_release(void*, DlumaXuiDocumentSource*)
{ assert(false); return 0; }

int main()
{
    uint64_t last = 0;
    for (unsigned i = 0; i < 2; ++i) {
        uint64_t token = 999;
        assert(dluma_xui_document_service_begin(7,1,3,L"C:\\unused",
            "original.xui","replacement.xui",&token)==DLUMA_XUI_DOCUMENT_SOURCE_FAILED);
        assert(token==0 && !g_worker && !g_backend.entered);
        assert(g_backend.original_valid); // No worker or native rebuild ever ran.
        assert(!g_backend.original.handle && !g_backend.replacement.handle);
        assert(g_backend.identity.token>last); last=g_backend.identity.token;
        dluma_xui_document_service_revoke(7,1);
        dluma_xui_document_service_pump();
        assert(g_backend.state==DLUMA_XUI_DOCUMENT_RESTORED);
        assert(!g_backend.entered && native_checks==0 && native_rebuilds==0);
    }
    assert(attempts==2 && dluma_xui_document_service_shutdown());
    dluma_xui_document_service_pump();
    assert(native_checks==0 && native_rebuilds==0);
    std::puts("XUI document thread-failure cleanup passed");
}
