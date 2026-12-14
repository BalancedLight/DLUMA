from pathlib import Path
import subprocess


def test_location_bindings_follow_survivors_but_reject_mid_rebuild_changes(tmp_path):
    root = Path(__file__).resolve().parents[1]
    native = (root / 'src/fixes/custom_map_asset_isolation/NativeXuiDocumentIntegration.inl').read_text()
    functions = native[native.index('bool DocumentLocations('):native.index('bool NativeDocumentSnapshot(')]
    stubs = r'''
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstring>
#include "dlw_xui_document_backend.h"
struct {uintptr_t gamedll_base;} g_context;
struct Location {uint64_t pad[2];uintptr_t receiver;};
static Location a{{},1}, b{{},0}, c{{},1}, d{{},1};
static Location* entries[]={&a,&b,&d};
static uintptr_t vector_ptr=(uintptr_t)entries;
static unsigned fixture_count=3;
struct XuiDocumentInvocation {void* level;uintptr_t manager;uint64_t manager_generation;};
struct DlumaXuiReceiverObservation {uint64_t manager_generation;};
static int dluma_xui_observe_borrowed_receiver(void* p,void*,void*,int,DlumaXuiReceiverObservation* s) {s->manager_generation=1;return p!=nullptr;}
static bool NativeDocumentCurrent(const DlumaXuiDocumentIdentity*) {return true;}
static void dluma_log_u64(const char*,const char*,uint64_t) {}
static bool DocumentDiagnosticFailure(unsigned,unsigned=0,uintptr_t=0,uintptr_t=0) {return false;}
static bool ReadBytes(uintptr_t addr,void* out,size_t n) {
  if(addr==0x1DF5E50)addr=(uintptr_t)&vector_ptr;
  if(addr==0x1DF5E58)addr=(uintptr_t)&fixture_count;
  std::memcpy(out,(const void*)addr,n);return true;
}
'''
    checks = r'''
int main() {
    DlumaXuiDocumentSnapshot snapshot={}; XuiDocumentInvocation scope={nullptr,7,1};
    assert(DocumentLocations(&snapshot,false,nullptr));
    assert(DocumentLocations(&snapshot,true,&scope));
    // Between frames d leaves, c enters, and a moves with a temporarily null receiver.
    entries[0]=&b;entries[1]=&c;entries[2]=&a;a.receiver=0;
    assert(NativeDocumentPrepareRestore(nullptr,&snapshot));
    assert(snapshot.required_location_count==2 && snapshot.location_bound[0]==6);
    assert(!DocumentLocations(&snapshot,true,&scope));
    bool missing=false;
    assert(DocumentLocations(&snapshot,true,&scope,nullptr,&missing) && missing);
    std::swap(entries[0],entries[1]);missing=false;
    assert(!DocumentLocations(&snapshot,true,&scope,nullptr,&missing));
    std::swap(entries[0],entries[1]);
    a.receiver=1;assert(DocumentLocations(&snapshot,true,&scope));
    missing=false;assert(DocumentLocations(&snapshot,true,&scope,nullptr,&missing) && !missing);
    c.receiver=0;assert(!DocumentLocations(&snapshot,true,&scope));
    c.receiver=1;std::swap(entries[1],entries[2]);assert(!DocumentLocations(&snapshot,true,&scope));
    return 0;
}
'''
    (tmp_path / 'locations.cpp').write_text(stubs + functions + checks)
    batch = tmp_path / 'build.cmd'
    batch.write_text(f'@echo off\ncall "{root / "tools/setup_msvc.bat"}" || exit /b 1\n'
                     f'cl /nologo /W4 /WX /EHsc /I"{root / "src/game"}" locations.cpp || exit /b 1\n'
                     'locations.exe\nexit /b %errorlevel%\n')
    result = subprocess.run(['cmd.exe', '/d', '/c', str(batch)], cwd=tmp_path,
                            capture_output=True, text=True, timeout=60)
    assert result.returncode == 0, result.stdout + result.stderr
