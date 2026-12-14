#include "../src/fixes/custom_map_asset_isolation/PauseLoadBinding.h"
#include <cassert>
#include <cstdio>
using namespace dluma::fixes::custom_map_asset_isolation;
int main(){
 pause_binding::Context c{{10,11},12,13};xui_content::Input source{};
 source.complete=true;source.file={20,{30,31},21,22,file_lifetime::FileKind::Zip,file_lifetime::Life::Live};source.selected_source={30,31};source.realm=xui_content::Realm::Project;source.source_epoch=13;
 unsigned char digest[32]={1};pause_binding::Binding a{},b{};file_lifetime::FileRecord opened{40,{},41,42,file_lifetime::FileKind::Win32,file_lifetime::Life::Live};
 assert(pause_binding::Begin(a,c,source,"same-output.xui",digest,64));
 assert(pause_binding::Observe(a,c,{30,31},"same-output.xui",opened,digest,64));
 source.selected_source.generation=32;source.file.source.generation=32;
 assert(pause_binding::Begin(b,c,source,"same-output.xui",digest,64));
 assert(!pause_binding::Observe(a,c,{30,32},"same-output.xui",opened,digest,64));
 assert(pause_binding::Observe(b,c,{30,32},"same-output.xui",opened,digest,64));
 auto changed=c;++changed.manager.generation;assert(!pause_binding::Observe(b,changed,{30,32},"same-output.xui",opened,digest,64));
 changed=c;++changed.serial;assert(!pause_binding::Observe(b,changed,{30,32},"same-output.xui",opened,digest,64));
 changed=c;++changed.epoch;assert(!pause_binding::Observe(b,changed,{30,32},"same-output.xui",opened,digest,64));
 assert(!pause_binding::Observe(b,c,{30,32},"same-output.xui",{},digest,64));
 digest[1]=2;assert(!pause_binding::Observe(b,c,{30,32},"same-output.xui",opened,digest,64));
 source.realm=xui_content::Realm::Unknown;source.source_epoch=0;
 assert(!pause_binding::Begin(b,c,source,"unknown.xui",digest,64));
 assert(pause_binding::Begin(b,c,source,"unknown.xui",digest,64,true));
 assert(b.source.realm==xui_content::Realm::Unknown);
 assert(pause_binding::Observe(b,c,{30,32},"unknown.xui",opened,digest,64));
 assert(!pause_binding::Observe(b,c,{30,33},"unknown.xui",opened,digest,64));
 source.selected_source={};assert(!pause_binding::Begin(b,c,source,"unknown.xui",digest,64,true));
 source.selected_source={30,32};source.realm=xui_content::Realm::Project;source.source_epoch=14;
 assert(!pause_binding::Begin(b,c,source,"wrong-epoch.xui",digest,64,true));
 source.complete=false;assert(!pause_binding::Begin(b,c,source,"same-output.xui",digest,64)&&!b.active);
 puts("pause load binding: distinct source generations with same output,manager/load/epoch replacement,failed open,digest mismatch,incomplete source passed");
}
