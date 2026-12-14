from pathlib import Path
s=Path('src/fixes/custom_map_asset_isolation/NativePauseXuiIntegration.inl').read_text()
a=s.index('audiocapture::NativeFilesystem g_pause_content_filesystem;');b=s.index('void PauseFallback',a)
assert 'g_audio_content_filesystem' not in s
root=Path('src/fixes/custom_map_asset_isolation/CustomMapAssetIsolationFix.cpp').read_text()
start=root.index('void PrepareNativeFileBridge() noexcept')
block=root[start:root.index('bool BuildNativeFileHookPlan()',start)]
assert block.index('PreparePauseSourceFilesystem();')<block.index('file_observation::Prepare(')
assert root.index('PrepareNativeFileBridge();BuildXuiLoadHookPlan();')>start
header="""#include <cassert>
#include <cstdint>
#include <cstddef>
using Reader=bool(*)(void*,std::uintptr_t,void*,std::size_t) noexcept;
static bool ReadAudioBaselineMemory(void*,std::uintptr_t,void*,std::size_t) noexcept{return true;}
static struct {std::uintptr_t filesystem_base;} g_context;
static bool g_filesystem_full_profile_valid;
static bool permit;
static unsigned calls;
namespace audiocapture {
struct NativeFilesystem {std::uintptr_t base;Reader read_memory;void*user;bool validated;};
bool ValidateNativeFilesystem(NativeFilesystem*p,bool exact) noexcept {++calls;assert(!p->user);p->validated=exact&&permit&&p->base&&p->read_memory;return p->validated;}
}
"""
body="""
int main(){g_context.filesystem_base=42;g_filesystem_full_profile_valid=true;permit=true;
PreparePauseSourceFilesystem();assert(calls==1&&g_pause_content_filesystem.validated);
assert(g_pause_content_filesystem.base==42&&g_pause_content_filesystem.read_memory==&ReadAudioBaselineMemory);
permit=false;PreparePauseSourceFilesystem();assert(calls==2&&!g_pause_content_filesystem.validated);
permit=true;g_filesystem_full_profile_valid=false;PreparePauseSourceFilesystem();assert(!g_pause_content_filesystem.validated);
g_filesystem_full_profile_valid=true;g_context.filesystem_base=0;PreparePauseSourceFilesystem();assert(!g_pause_content_filesystem.validated);
g_context.filesystem_base=84;PreparePauseSourceFilesystem();assert(g_pause_content_filesystem.validated&&g_pause_content_filesystem.base==84);return 0;}
"""
Path('build/menu-tests').mkdir(parents=True,exist_ok=True)
Path('build/menu-tests/pause_filesystem_init.cpp').write_text(header+s[a:b]+body)
print('Extracted production initializer; independent source-reader and observation-only startup wiring verified')
