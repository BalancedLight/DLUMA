#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN 1
#endif
#include <windows.h>
#include <stddef.h>
#include "dlw_pause_xui.h"
#include "dlw_pause_xui_preload.h"
extern "C" void dluma_sha256_bytes_hex(const void*,size_t,char*);
namespace {
struct Cached {char hash[65],path[1024];HANDLE pin;};
SRWLOCK lock=SRWLOCK_INIT;
Cached cache[32]={};unsigned count=0;
const char* MenuSource(const char* value){
 if(!value)return nullptr;
 char path[256]={};unsigned n=0;
 for(;n<255&&value[n];++n)path[n]=value[n]=='\\'?'/':value[n];
 if(value[n])return nullptr;
 if(!lstrcmpiA(path,"MenuInGame.xui")||!lstrcmpiA(path,"data/menu/scr/MenuInGame.xui"))return "data/menu/scr/MenuInGame.xui";
 if(!lstrcmpiA(path,"MenuOptionsInGame.xui")||!lstrcmpiA(path,"data/menu/scr/MenuOptionsInGame.xui"))return "data/menu/scr/MenuOptionsInGame.xui";
 return nullptr;
}
bool Same(HANDLE file,const void*bytes,uint32_t size){LARGE_INTEGER length={};if(!GetFileSizeEx(file,&length)||length.QuadPart!=size)return false;BYTE block[4096];uint32_t at=0;while(at<size){DWORD got=0,wanted=size-at;if(wanted>sizeof(block))wanted=sizeof(block);if(!ReadFile(file,block,wanted,&got,nullptr)||got!=wanted)return false;for(DWORD i=0;i<got;++i)if(block[i]!=static_cast<const BYTE*>(bytes)[at+i])return false;at+=got;}return true;}
bool Store(const void*bytes,uint32_t size,char*out,uint32_t cap){char hash[65]={};dluma_sha256_bytes_hex(bytes,size,hash);AcquireSRWLockExclusive(&lock);
 for(unsigned i=0;i<count;++i)if(!lstrcmpA(cache[i].hash,hash)){bool ok=lstrlenA(cache[i].path)<static_cast<int>(cap);if(ok)lstrcpyA(out,cache[i].path);ReleaseSRWLockExclusive(&lock);return ok;}
 if(count==32){ReleaseSRWLockExclusive(&lock);return false;}
 wchar_t path[512]={};DWORD n=GetTempPathW(380,path);if(!n||n>=380){ReleaseSRWLockExclusive(&lock);return false;}
 const wchar_t prefix[]=L"DLUMA-pause-";for(unsigned i=0;prefix[i];++i)path[n++]=prefix[i];DWORD pid=GetCurrentProcessId();const wchar_t hex[]=L"0123456789abcdef";
 for(int shift=28;shift>=0;shift-=4)path[n++]=hex[(pid>>shift)&15];path[n++]=L'-';for(unsigned i=0;i<64;++i)path[n++]=static_cast<wchar_t>(hash[i]);lstrcpyW(path+n,L".xui");
 HANDLE file=CreateFileW(path,GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_TEMPORARY,nullptr);
 if(file!=INVALID_HANDLE_VALUE){DWORD written=0;bool ok=WriteFile(file,bytes,size,&written,nullptr)&&written==size&&FlushFileBuffers(file);CloseHandle(file);if(!ok){DeleteFileW(path);ReleaseSRWLockExclusive(&lock);return false;}}
 else if(GetLastError()!=ERROR_FILE_EXISTS){ReleaseSRWLockExclusive(&lock);return false;}
 // Verify under a read pin that denies writers/deletion, including preexisting
 // same-PID cache files. Never overwrite an existing path on a hash/name match.
 file=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
 if(file==INVALID_HANDLE_VALUE||!Same(file,bytes,size)){if(file!=INVALID_HANDLE_VALUE)CloseHandle(file);ReleaseSRWLockExclusive(&lock);return false;}
 Cached&c=cache[count];int len=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,path,-1,c.path,sizeof(c.path),nullptr,nullptr);
 if(len<=0||static_cast<uint32_t>(len)>cap){CloseHandle(file);ReleaseSRWLockExclusive(&lock);return false;}
 lstrcpyA(c.hash,hash);c.pin=file;++count;lstrcpyA(out,c.path);ReleaseSRWLockExclusive(&lock);return true;
}
}
extern "C" int dluma_pause_xui_prepare_with_receipt(const char*input,DlumaPauseReadSource read,void*user,char*out,uint32_t cap,DlumaPauseDerivation*receipt){
 if(receipt)ZeroMemory(receipt,sizeof(*receipt));
 const char* logical=MenuSource(input);
 if(out&&cap)out[0]=0;if(!out||!cap||!read||!logical)return 0;
 void*source=nullptr;uint32_t size=0;if(!read(user,logical,&source,&size)||!source||!size||size>8U*1024U*1024U){if(source)HeapFree(GetProcessHeap(),0,source);return 0;}
 DlumaPauseDerivation proof={};proof.source_bytes=size;dluma_sha256_bytes_hex(source,size,proof.source_sha256);
 void*derived=nullptr;uint32_t derived_size=0;int result=!lstrcmpA(logical,"data/menu/scr/MenuInGame.xui") ? dluma_pause_xui_augment(source,size,nullptr,&derived,&derived_size) : dluma_pause_options_xui_augment(source,size,&derived,&derived_size);HeapFree(GetProcessHeap(),0,source);
 bool stored=result==1&&derived&&Store(derived,derived_size,out,cap);
 if(stored){proof.derived_bytes=derived_size;dluma_sha256_bytes_hex(derived,derived_size,proof.derived_sha256);if(receipt)*receipt=proof;}
 dluma_pause_xui_free(derived);return stored?1:0;
}
extern "C" int dluma_pause_xui_prepare(const char*input,DlumaPauseReadSource read,void*user,char*out,uint32_t cap){return dluma_pause_xui_prepare_with_receipt(input,read,user,out,cap,nullptr);}
