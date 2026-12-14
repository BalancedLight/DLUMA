// Additive pause XML input on the existing shared load hook. No new detour.
#include "../../dlw_pause_xui_preload.h"
// XUI source reads must not depend on enabling the unrelated audio hook plan.
audiocapture::NativeFilesystem g_pause_content_filesystem;
void PreparePauseSourceFilesystem() noexcept {
    g_pause_content_filesystem={};
    g_pause_content_filesystem.base=g_context.filesystem_base;
    g_pause_content_filesystem.read_memory=&ReadAudioBaselineMemory;
    (void)audiocapture::ValidateNativeFilesystem(&g_pause_content_filesystem,g_filesystem_full_profile_valid);
}
void PauseFallback(unsigned stage,const char*reason)noexcept {
    static volatile LONG emitted[16]={};
    if(stage<16&&dluma_atomic_compare_exchange(&emitted[stage],1,0)==0)dluma_log_pair("INFO","pause_xui_route",reason);
}
struct PauseSourceRead {xui_content::Input input{};};
__declspec(thread) pause_binding::Binding* g_pause_load_binding=nullptr;
void* __fastcall HookFsOpen(const char*,int,std::uint32_t) noexcept;
int ReadEffectivePauseSource(void*user,const char*logical,void**out,std::uint32_t*size)noexcept
{
    *out=nullptr;*size=0;
    if(!g_pause_content_filesystem.validated||!g_native_file_bridge_prepared){PauseFallback(1,"filesystem_not_ready");return 0;}
    // Existing VFS wrapper includes normal source priority and asset overrides.
    // The enclosing retaining/load scopes keep this independent open attributed
    // as an input to the same XML load, including packed/custom source identity.
    auto handle=reinterpret_cast<std::uintptr_t>(HookFsOpen(logical,0,0));
    if(!handle){PauseFallback(2,"effective_open_failed");return 0;}
    struct Close {std::uintptr_t handle;~Close(){(void)audiocapture::CloseNativeOwned(&g_pause_content_filesystem,handle);}}close{handle};
    files::FileRecord before={},after={};
    if(!filebridge::FileIdentity(&g_native_file_bridge,handle,&before)||before.life!=files::Life::Live)return 0;
    auto length=audiocapture::LengthNativeOwned(&g_pause_content_filesystem,handle);
    if(!length||length>8U*1024U*1024U)return 0;
    void*bytes=HeapAlloc(GetProcessHeap(),0,static_cast<SIZE_T>(length));if(!bytes)return 0;
    std::uint64_t at=0;bool valid=true;
    while(at<length){auto wanted=length-at;if(wanted>audiocapture::kReadChunk)wanted=audiocapture::kReadChunk;
        auto got=audiocapture::ReadNativeOwned(&g_pause_content_filesystem,handle,static_cast<BYTE*>(bytes)+at,static_cast<SIZE_T>(wanted));
        if(!got||got>wanted){valid=false;break;}at+=got;}
    valid=valid&&filebridge::FileIdentity(&g_native_file_bridge,handle,&after)&&
        after.file==before.file&&after.kind==before.kind&&after.generation==before.generation&&after.root==before.root&&after.source.address==before.source.address&&
        after.source.generation==before.source.generation&&after.life==files::Life::Live&&
        audiocapture::LengthNativeOwned(&g_pause_content_filesystem,handle)==length;
    if(!valid){HeapFree(GetProcessHeap(),0,bytes);return 0;}
    if(!user||!g_xui_input_frame_count){HeapFree(GetProcessHeap(),0,bytes);return 0;}
    auto observed=g_xui_input_frames[g_xui_input_frame_count-1]->instance_input;
    if(!observed.complete||observed.file.file!=handle||observed.file.generation!=before.generation||observed.file.root!=before.root){PauseFallback(3,"source_observation_missing_or_stale");HeapFree(GetProcessHeap(),0,bytes);return 0;}
    static_cast<PauseSourceRead*>(user)->input=observed;
    *out=bytes;*size=static_cast<std::uint32_t>(length);return 1;
}
pause_binding::Context PauseLoadContext()noexcept {
    if(!g_xui_input_frame_count)return {};
    const auto& load=g_xui_input_frames[g_xui_input_frame_count-1]->load;
    xui_content::Key current={};std::uint32_t epoch=0;
    if(!load.active||!ReadXuiManagerKey(load.owner.manager,&current)||current.generation!=load.owner.generation||!content::TryGetCurrentEpochId(&g_content_ledger,&epoch)||epoch!=load.epoch)return {};
    return {current,load.serial,epoch};
}
bool ValidatePauseGeneratedOpen(pause_binding::Binding* binding,void*file,const char*path,xui_content::Input*out,bool explicit_provider)noexcept {
    if(explicit_provider || !g_xui_input_frame_count ||
       !pause_binding::CanSelect(binding->frame,reinterpret_cast<std::uintptr_t>(g_xui_input_frames[g_xui_input_frame_count-1])))return false;
    files::SourceKey current={};xui_content::Input generated={};
    if(!filebridge::SourceIdentity(&g_native_file_bridge,binding->source.selected_source.address,&current)||!pause_binding::Current(*binding,PauseLoadContext(),current)||
       !filebridge::FileIdentity(&g_native_file_bridge,reinterpret_cast<std::uintptr_t>(file),&generated.file)||!DigestProductionXuiInput(generated.file,binding->context.serial,&generated))return false;
    files::FileRecord after={};
    if(!filebridge::FileIdentity(&g_native_file_bridge,generated.file.file,&after)||after.generation!=generated.file.generation||after.root!=generated.file.root||after.kind!=generated.file.kind||after.source.address!=generated.file.source.address||after.source.generation!=generated.file.source.generation||after.life!=files::Life::Live)return false;
    if(!filebridge::SourceIdentity(&g_native_file_bridge,binding->source.selected_source.address,&current))return false;
    if(!out)return false;
    if(trace::CopyReadableCString(generated.path,sizeof(generated.path),path,sizeof(generated.path))!=trace::AssetTraceStringCopyResult::Copied)return false;
    if(!pause_binding::Observe(*binding,PauseLoadContext(),current,path,after,generated.sha256,generated.bytes))return false;
    generated.file=after;generated.selected_source=after.source;
    generated.realm=binding->source.realm;generated.source_epoch=binding->source.source_epoch;generated.complete=true;
    auto&edge=generated.derivation;edge.manager=binding->context.manager;edge.load_serial=binding->context.serial;edge.load_epoch=binding->context.epoch;
    edge.source_file=binding->source.file;edge.selected_source=binding->source.selected_source;edge.source_bytes=binding->source.bytes;
    std::memcpy(edge.source_sha256,binding->source.sha256,sizeof(edge.source_sha256));edge.active=true;
    *out=generated;
    dluma_log_pair("INFO","pause_generated_open","load_scoped_origin_matched");return true;
}
bool ObservePauseGeneratedOpen(void*file,const char*path,xui_content::Input*out,bool explicit_provider)noexcept {
    auto* binding=g_pause_load_binding;
    if(!binding || !path || std::strcmp(path,binding->path))return false;
    return pause_binding::RecordMatchingOpen(*binding,ValidatePauseGeneratedOpen(binding,file,path,out,explicit_provider));
}
struct PauseXuiPreload {
    DocumentString replacement={};char derived[1024]={};pause_binding::Binding binding{};pause_binding::Binding* previous=nullptr;std::uintptr_t preflight=0;
    XuiInputFrame* frame=nullptr;bool selected=false;
    PauseXuiPreload(){previous=g_pause_load_binding;g_pause_load_binding=nullptr;}
    void Complete(bool succeeded)noexcept {
        if(selected&&frame&&!pause_binding::ParserComplete(binding,succeeded,g_xui_input_frame_count?reinterpret_cast<std::uintptr_t>(g_xui_input_frames[g_xui_input_frame_count-1]):0))frame->incomplete_input=true;
    }
    ~PauseXuiPreload(){g_pause_load_binding=previous;if(preflight)(void)audiocapture::CloseNativeOwned(&g_pause_content_filesystem,preflight);}

    const void* Select(const void*input,XuiInputFrame* actual)noexcept {
        PauseDiagnosticRoute(input,1);
        DocumentString name={};char logical[256]={};
        if(!ReadBytes(reinterpret_cast<std::uintptr_t>(input),&name,sizeof(name))||!name.data||name.size>=sizeof(logical)||
           !ReadBytes(reinterpret_cast<std::uintptr_t>(name.data),logical,name.size))return input;
        const bool pause=PauseDiagnosticName(logical);
        if(pause)PauseFallback(0,"pause_xml_coordinator_seen");
        if(!actual||!actual->load.active||!g_xui_input_frame_count||!pause_binding::CanSelect(reinterpret_cast<std::uintptr_t>(actual),reinterpret_cast<std::uintptr_t>(g_xui_input_frames[g_xui_input_frame_count-1]))){if(pause)PauseFallback(4,"untracked_or_wrong_frame");return input;}
        frame=actual;
        DlumaPauseDerivation proof={};PauseSourceRead source{};
        if(!dluma_pause_xui_prepare_with_receipt(logical,&ReadEffectivePauseSource,&source,derived,sizeof(derived),&proof)){if(pause)PauseFallback(5,"source_transform_or_cache_fallback");return input;}
        static const char hex[]="0123456789abcdef";
        if(source.input.bytes!=proof.source_bytes)return input;
        for(unsigned i=0;i<32;++i)if(proof.source_sha256[2*i]!=hex[source.input.sha256[i]>>4]||proof.source_sha256[2*i+1]!=hex[source.input.sha256[i]&15])return input;
        unsigned char digest[32]={};
        for(unsigned i=0;i<32;++i){unsigned value=0;for(unsigned j=0;j<2;++j){char c=proof.derived_sha256[i*2+j];if(c>='0'&&c<='9')value=value*16+unsigned(c-'0');else if(c>='a'&&c<='f')value=value*16+unsigned(c-'a'+10);else return input;}digest[i]=static_cast<unsigned char>(value);}
        if(!pause_binding::Begin(binding,PauseLoadContext(),source.input,derived,digest,proof.derived_bytes,g_xui_observation_only&&!g_fix_enabled)){if(pause)PauseFallback(6,"load_binding_refused");return input;}
        if(source.input.realm==xui_content::Realm::Unknown)frame->incomplete_input=true;
        binding.frame=reinterpret_cast<std::uintptr_t>(frame);g_pause_load_binding=&binding;
        preflight=reinterpret_cast<std::uintptr_t>(HookFsOpen(derived,0,0));
        if(!preflight||!binding.observed||binding.rejected){PauseFallback(7,"generated_preflight_refused");g_pause_load_binding=nullptr;binding.active=false;return input;}
        // The actual parser open is independently matched by the same scoped
        // observer. This does not relabel generated native provider identity.
        binding.observed=false;binding.parser=true;selected=true;
        std::uint32_t length=0;while(length<sizeof(derived)&&derived[length])++length;
        if(length==sizeof(derived))return input;replacement={derived,length,length};
        dluma_log_pair("INFO","pause_xui_source_sha256",proof.source_sha256);
        dluma_log_pair("INFO","pause_xui_derived_sha256",proof.derived_sha256);
        dluma_log_pair("INFO","pause_xui_derived_path",derived);
        dluma_log_pair("INFO","pause_xui_preload","additive_source_selected");return &replacement;
    }
};
