#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include "../src/game/dlw_xui_document_native.h"
static DWORD g_main;
static uint32_t g_map=3;
static int g_rebuilds;
static bool fail_replacement,fail_original;
static bool wait_for_binding;
static unsigned refreshed;
extern "C" DlumaXuiDocumentRebuildResult dluma_xui_document_native_verify(void*,const DlumaXuiDocumentIdentity*,const DlumaXuiDocumentSource*,const DlumaXuiDocumentSnapshot*)
{assert(GetCurrentThreadId()==g_main);return wait_for_binding?DLUMA_XUI_DOCUMENT_REBUILD_WAIT_LOCATION:DLUMA_XUI_DOCUMENT_REBUILD_SUCCEEDED;}
extern "C" int dluma_xui_document_native_prepare_restore(void*,const DlumaXuiDocumentIdentity*,DlumaXuiDocumentSnapshot*)
{assert(GetCurrentThreadId()==g_main);++refreshed;return 1;}
static HANDLE g_entered,g_continue;
static volatile LONG g_hold;
extern "C" void dluma_sha256_bytes_hex(const void*,size_t,char* out){if(InterlockedExchange(&g_hold,0)){SetEvent(g_entered);assert(WaitForSingleObject(g_continue,5000)==WAIT_OBJECT_0);}std::memset(out,'a',64);out[64]=0;}
extern "C" int dluma_xui_document_native_ready(){assert(GetCurrentThreadId()==g_main);return 1;}
extern "C" int dluma_xui_document_native_configured(){return 1;}
extern "C" int dluma_xui_document_native_bind(const DlumaXuiDocumentIdentity*){assert(GetCurrentThreadId()==g_main);return 1;}
extern "C" int dluma_xui_document_native_current(void*,const DlumaXuiDocumentIdentity* i){assert(GetCurrentThreadId()==g_main);return i->map_generation==g_map;}
extern "C" int dluma_xui_document_native_snapshot(void*,DlumaXuiDocumentSnapshot* s){assert(GetCurrentThreadId()==g_main);*s={};return 1;}
extern "C" DlumaXuiDocumentRebuildResult dluma_xui_document_native_rebuild(void*,const DlumaXuiDocumentIdentity*,const DlumaXuiDocumentSource* source,const DlumaXuiDocumentSnapshot*){
 assert(GetCurrentThreadId()==g_main);++g_rebuilds;
 if(wait_for_binding)return DLUMA_XUI_DOCUMENT_REBUILD_WAIT_LOCATION;
 bool replacement=std::strstr(source->path,"replacement.xui")!=nullptr;
 return (replacement?fail_replacement:fail_original)?DLUMA_XUI_DOCUMENT_REBUILD_ENTERED_FAILURE:DLUMA_XUI_DOCUMENT_REBUILD_SUCCEEDED;
}
static void Write(const char* p,const char* s){FILE* f=nullptr;assert(!fopen_s(&f,p,"wb"));assert(std::fwrite(s,1,std::strlen(s),f)==std::strlen(s));assert(!std::fclose(f));}
static DlumaXuiDocumentStatus Await(uint64_t owner,uint32_t map,uint64_t token){DlumaXuiDocumentStatus s={};for(unsigned i=0;i<5000;++i){assert(dluma_xui_document_service_status(owner,1,map,token,&s)==0);if(s.state!=DLUMA_XUI_DOCUMENT_PREPARING)return s;Sleep(1);}assert(false);return s;}
static void Writable(){HANDLE h=CreateFileW(L"project\\data\\original.xui",GENERIC_WRITE,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);assert(h!=INVALID_HANDLE_VALUE);assert(CloseHandle(h));}
int main(){
 g_main=GetCurrentThreadId();g_entered=CreateEventW(nullptr,TRUE,FALSE,nullptr);g_continue=CreateEventW(nullptr,TRUE,FALSE,nullptr);assert(g_entered&&g_continue);
 assert(CreateDirectoryW(L"project",nullptr));assert(CreateDirectoryW(L"project\\data",nullptr));
 const char* xml="<XuiCanvas><Properties><Width>1280</Width></Properties><XuiScene><Properties><Id>HUD_DI</Id><ClassOverride>HUDScreenBase</ClassOverride></Properties></XuiScene></XuiCanvas>";
 Write("project/data/original.xui",xml);Write("project/data/replacement.xui",xml);WCHAR project[2048];assert(GetFullPathNameW(L"project",2048,project,nullptr));uint64_t token=0;
 assert(dluma_xui_document_service_begin(7,1,3,project,"original.xui","replacement.xui",&token)==0&&token);assert(Await(7,3,token).state==DLUMA_XUI_DOCUMENT_READY);
 char path[DLUMA_XUI_DOCUMENT_PATH_CAPACITY] = {};
 assert(dluma_xui_document_service_source(7,1,3,token,path)==DLUMA_XUI_DOCUMENT_UNAVAILABLE);
 dluma_xui_document_service_pump();DlumaXuiDocumentStatus s={};assert(dluma_xui_document_service_status(7,1,3,token,&s)==0&&s.state==DLUMA_XUI_DOCUMENT_APPLIED);assert(g_rebuilds==1);
 assert(dluma_xui_document_service_source(7,1,3,token,path)==0 && !std::strcmp(path,"replacement.xui"));
 assert(dluma_xui_document_service_source(8,1,3,token,path)==DLUMA_XUI_DOCUMENT_INVALID && !path[0]);
 assert(dluma_xui_document_service_restore(8,1,3,token)==DLUMA_XUI_DOCUMENT_INVALID);assert(dluma_xui_document_service_restore(7,1,3,token)==0);dluma_xui_document_service_pump();assert(dluma_xui_document_service_status(7,1,3,token,&s)==0&&s.state==DLUMA_XUI_DOCUMENT_RESTORED);Writable();
 // Actual native map destruction can race the worker's immutable preflight.
 assert(dluma_xui_document_service_source(7,1,3,token,path)==0 && !std::strcmp(path,"original.xui"));
 dluma_xui_document_service_map_destroyed(3);
 assert(dluma_xui_document_service_source(7,1,3,token,path)==DLUMA_XUI_DOCUMENT_SCOPE_LOST && !path[0]);
 InterlockedExchange(&g_hold,1);assert(dluma_xui_document_service_begin(8,1,3,project,"original.xui","replacement.xui",&token)==0);assert(WaitForSingleObject(g_entered,5000)==WAIT_OBJECT_0);
 dluma_xui_document_service_map_destroyed(3);g_map=4;SetEvent(g_continue);(void)Await(8,3,token);for(unsigned i=0;i<20;++i){dluma_xui_document_service_pump();Sleep(1);}Writable();assert(g_rebuilds==2);
 fail_replacement=true;
 for(bool uncertain: {false,true}) {
     fail_original=uncertain;
     assert(dluma_xui_document_service_begin(7,1,4,project,"original.xui","replacement.xui",&token)==0);
     assert(Await(7,4,token).state==DLUMA_XUI_DOCUMENT_READY);
     dluma_xui_document_service_pump();
     if(uncertain) {
         assert(dluma_xui_document_service_source(7,1,4,token,path)==DLUMA_XUI_DOCUMENT_UNAVAILABLE && !path[0]);
         fail_original=false;
         assert(dluma_xui_document_service_restore(7,1,4,token)==0);
         dluma_xui_document_service_pump();
     }
     assert(dluma_xui_document_service_source(7,1,4,token,path)==0 && !std::strcmp(path,"original.xui"));
 }
 assert(refreshed==1); // Failed apply and explicit recovery must retain the pre-failure baseline.
 fail_original=fail_replacement=false;
 assert(dluma_xui_document_service_begin(7,1,4,project,"original.xui","replacement.xui",&token)==0);
 assert(Await(7,4,token).state==DLUMA_XUI_DOCUMENT_READY);
 wait_for_binding=true;int previous_rebuilds=g_rebuilds;
 dluma_xui_document_service_pump();dluma_xui_document_service_pump();
 assert(dluma_xui_document_service_status(7,1,4,token,&s)==0 && s.state==DLUMA_XUI_DOCUMENT_APPLYING);
 assert(dluma_xui_document_service_source(7,1,4,token,path)==DLUMA_XUI_DOCUMENT_UNAVAILABLE);
 wait_for_binding=false;dluma_xui_document_service_pump();
 assert(dluma_xui_document_service_source(7,1,4,token,path)==0 && !std::strcmp(path,"replacement.xui"));
 assert(g_rebuilds==previous_rebuilds+1);
 wait_for_binding=true;assert(dluma_xui_document_service_restore(7,1,4,token)==0);
 dluma_xui_document_service_pump();dluma_xui_document_service_pump();
 assert(dluma_xui_document_service_status(7,1,4,token,&s)==0 && s.state==DLUMA_XUI_DOCUMENT_RESTORING);
 wait_for_binding=false;dluma_xui_document_service_pump();
 assert(dluma_xui_document_service_source(7,1,4,token,path)==0 && !std::strcmp(path,"original.xui"));
 assert(g_rebuilds==previous_rebuilds+2);Writable();
 assert(dluma_xui_document_service_shutdown());assert(CloseHandle(g_entered)&&CloseHandle(g_continue));std::puts("XUI document service passed");
}
