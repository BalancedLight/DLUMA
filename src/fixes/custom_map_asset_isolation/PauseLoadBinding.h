#ifndef DLUMA_PAUSE_LOAD_BINDING_H
#define DLUMA_PAUSE_LOAD_BINDING_H
#include "NativeXuiContentOwner.h"
#include <cstring>
namespace dluma::fixes::custom_map_asset_isolation::pause_binding {
struct Context {xui_content::Key manager;std::uint64_t serial;std::uint32_t epoch;};
struct Binding {Context context{};xui_content::Input source{};char path[1024]{};unsigned char digest[32]{};std::uint64_t bytes=0;file_lifetime::FileRecord opened{};std::uintptr_t frame=0;bool active=false,observed=false,parser=false,rejected=false;};
inline bool CanSelect(std::uintptr_t frame,std::uintptr_t top)noexcept{return frame&&frame==top;}
// Once a matching open is unverified, a different open in the same load
// cannot establish which bytes the parser consumed.
inline bool RecordMatchingOpen(Binding& binding,bool verified)noexcept{
    if(!verified)binding.rejected=true;
    return verified;
}
inline bool ParserComplete(const Binding&b,bool succeeded,std::uintptr_t top)noexcept{return b.active&&b.parser&&b.observed&&!b.rejected&&succeeded&&CanSelect(b.frame,top);}
inline bool Same(Context a,Context b)noexcept{return a.manager.manager==b.manager.manager&&a.manager.generation==b.manager.generation&&a.serial==b.serial&&a.epoch==b.epoch;}
inline bool Current(const Binding&b,Context c,file_lifetime::SourceKey source)noexcept{return b.active&&Same(b.context,c)&&source.address==b.source.selected_source.address&&source.generation==b.source.selected_source.generation;}
inline bool Begin(Binding&b,Context c,const xui_content::Input&source,const char*path,const unsigned char*digest,std::uint64_t bytes,bool observation_only=false)noexcept{
 b={};if(!c.manager.manager||!c.manager.generation||!c.serial||!source.complete||!source.file.root||!source.file.generation||!source.selected_source.address||!source.selected_source.generation||!path||!digest||!bytes)return false;
 // Observation-only mode has exact source lifetimes but no isolation realm.
 // Preserve Unknown; this permission to derive bytes grants no restoration authority.
 if((source.realm==xui_content::Realm::Unknown&&!observation_only)||(source.realm==xui_content::Realm::Project&&source.source_epoch!=c.epoch))return false;
 std::size_t n=0;while(n<sizeof(b.path)&&path[n])++n;if(!n||n==sizeof(b.path))return false;
 b.context=c;b.source=source;std::memcpy(b.path,path,n+1);std::memcpy(b.digest,digest,32);b.bytes=bytes;b.active=true;return true;
}
inline bool Observe(Binding&b,Context c,file_lifetime::SourceKey source,const char*path,const file_lifetime::FileRecord&file,const unsigned char*digest,std::uint64_t bytes)noexcept{
 if(!Current(b,c,source)||!path||std::strcmp(path,b.path)||!digest||std::memcmp(digest,b.digest,32)||bytes!=b.bytes||!file.file||!file.generation||!file.root||file.life!=file_lifetime::Life::Live)return false;
 b.opened=file;b.observed=true;return true;
}
}
#endif
