#include "../src/fixes/custom_map_asset_isolation/NativeXuiContentOwner.cpp"
#include <cassert>
#include <cstdio>
using namespace dluma::fixes::custom_map_asset_isolation;
int main(){
 static xui_content::State state;assert(xui_content::SealStartup(&state));xui_content::Load load{};
 assert(xui_content::Begin(&state,{10,11},13,xui_content::Route::Xml,false,&load));
 xui_content::Input i{};i.complete=true;i.file={40,{},41,42,file_lifetime::FileKind::Win32,file_lifetime::Life::Live};i.path[0]='x';i.sha256[0]=1;i.bytes=64;i.realm=xui_content::Realm::Project;i.source_epoch=13;
 i.derivation={{10,11},load.serial,13,{20,{30,31},21,22,file_lifetime::FileKind::Zip,file_lifetime::Life::Live},{30,31},{2},128,true};
 assert(xui_content::Valid(i,load));assert(!i.selected_source.address); // Real generated provider is not forged.
 auto changed=i;changed.derivation.selected_source.generation=32;assert(!xui_content::Valid(changed,load));
 changed.derivation.source_file.source.generation=32;assert(xui_content::Valid(changed,load)); // Separate source edge, same output.
 changed=i;++changed.derivation.manager.generation;assert(!xui_content::Valid(changed,load));
 changed=i;++changed.derivation.load_serial;assert(!xui_content::Valid(changed,load));
 changed=i;++changed.derivation.load_epoch;assert(!xui_content::Valid(changed,load));
 changed=i;changed.file={};assert(!xui_content::Valid(changed,load));
 changed=i;changed.derivation.active=false;assert(!xui_content::Valid(changed,load)); // Ordinary provider rules unchanged.
 changed=i;changed.realm=xui_content::Realm::Unknown;changed.source_epoch=0;
 assert(!xui_content::Valid(changed,load)); // Observation-only derivation cannot authorize restoration.
 assert(xui_content::Observe(&state,&load,i));assert(load.dirty);assert(state.input_count==0);
 bool affected=false;assert(xui_content::End(&state,&load,false,&affected)&&affected);
 assert(xui_content::OwnerDestroyed(&state,{10,11}));
 puts("derived ledger: exact edge,source generation separation,manager/load/epoch mismatch,missing file,ordinary fallback and project teardown passed");
}
