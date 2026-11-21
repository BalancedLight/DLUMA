#include "../src/fixes/custom_map_asset_isolation/NativeXuiContentOwner.cpp"
#include "../src/fixes/custom_map_asset_isolation/PauseLoadBinding.h"
#include <cassert>
#include <cstdio>
#include <initializer_list>
using namespace dluma::fixes::custom_map_asset_isolation;
namespace xui_instance {enum class Origin {UiLoadUnknown,UiLoadProject,UiLoadGlobal};}
int main(){
 static xui_content::State states[5];for(int scenario=0;scenario<5;++scenario){auto&state=states[scenario];assert(xui_content::SealStartup(&state));xui_content::Load load{};
 assert(xui_content::Begin(&state,{10,11},13,xui_content::Route::Xml,false,&load));
 xui_content::Input i{};i.complete=true;i.file={40,{},41,42,file_lifetime::FileKind::Win32,file_lifetime::Life::Live};i.path[0]='x';i.sha256[0]=1;i.bytes=64;i.realm=xui_content::Realm::Project;i.source_epoch=13;
 i.derivation={{10,11},load.serial,13,{20,{30,31},21,22,file_lifetime::FileKind::Zip,file_lifetime::Life::Live},{30,31},{2},128,true};
 assert(xui_content::Valid(i,load));assert(!i.selected_source.address); // Real generated provider is not forged.

 printf("Input=%zu Derivation=%zu offset=%zu FileRecord=%zu\n",sizeof(i),sizeof(i.derivation),offsetof(xui_content::Input,derivation),sizeof(i.file));
 // Model the original read and generated preflight, then a successful parser
 // that supplies no generated-open observation. Use the production finish expression.
 auto original=i; original.file=i.derivation.source_file;original.selected_source=i.derivation.selected_source;original.derivation={};
 assert(xui_content::Observe(&state,&load,original));
 assert(xui_content::Observe(&state,&load,i));
 pause_binding::Binding binding{};binding.active=true;binding.parser=true;binding.frame=100;
 binding.observed=scenario!=0;binding.rejected=scenario==1;
 bool succeeded=scenario!=2;std::uintptr_t top=scenario==3?101:100;
 bool parser_observed=binding.observed,affected=false;
 struct Frame {xui_content::Load &load;bool incomplete_input; xui_content::Input instance_input;bool project_input;} frame{load,false,i,true};
 frame.incomplete_input=!pause_binding::ParserComplete(binding,succeeded,top);
 const bool complete=xui_content::End(&state,&load,false,&affected);
 const auto origin=!complete||frame.incomplete_input||!frame.load.input_count||frame.instance_input.realm==xui_content::Realm::Unknown?xui_instance::Origin::UiLoadUnknown:
                frame.project_input?xui_instance::Origin::UiLoadProject:
                affected?xui_instance::Origin::UiLoadUnknown:xui_instance::Origin::UiLoadGlobal;
 printf("parser_open_observed=%d complete=%d project_attribution=%d\n",int(parser_observed),int(complete),int(origin==xui_instance::Origin::UiLoadProject));
 assert((origin==xui_instance::Origin::UiLoadProject)==(scenario==4));
 }
 assert(!pause_binding::CanSelect(0,100));assert(!pause_binding::CanSelect(101,100));
 for(bool first_valid : {false,true}){
    pause_binding::Binding binding{};
    binding.active=true;binding.parser=true;binding.frame=100;binding.observed=true;
    pause_binding::RecordMatchingOpen(binding,first_valid);
    pause_binding::RecordMatchingOpen(binding,!first_valid);
    assert(!pause_binding::ParserComplete(binding,true,100));
 }
 puts("parser consumption: omitted open, conflicting provider, parser failure, wrong/nested untracked frame => Unknown; exact accepted parser => Project");
}
