"""Exercise the production named-frame adapter with controlled receiver generations."""
from pathlib import Path
import subprocess


def test_named_frame_rechecks_receiver_before_play(tmp_path):
    root = Path(__file__).resolve().parents[1]
    body = (root / 'src/game/dlw_hud_visibility_backend.c').read_text()
    start = body.index('static int dluma_hud_named_result')
    end = body.index('int dluma_hud_visibility_backend_apply_named', start)
    stubs = r"""
#include <cassert>
#include <cstdint>
#include <cstring>
#include <cfloat>
enum DlumaXuiNamedAction {DLUMA_XUI_TEXT_KEY=1,DLUMA_XUI_ANIMATION=2,DLUMA_XUI_ANIMATION_STOP=3};
struct HudString { const char *data;unsigned size,capacity; };
struct DlumaXuiReceiverObservation {uint64_t instance_generation,manager_generation,load_serial; bool exact_input;};
static unsigned lookups,jumps,plays,stops;static unsigned char playing=1;static bool replace,absent;static int children,frame_count=3;
static HudString fixture_text{};static unsigned writes;static bool mismatch;
static uintptr_t fixture_object[67]={0x9111F8};
bool dluma_hud_readable(const void* value,size_t){return value!=nullptr;}
static void dluma_log_line(const char*,const char*) {}
static void dluma_log_hex(const char*,const char*,unsigned) {}
static struct {
 uintptr_t engine;
 void (*set_text)(void*,const HudString*)=[](void*,const HudString* v){fixture_text=*v;++writes;};
 const HudString* (*get_text)(void*)=[](void*)->const HudString*{return mismatch?nullptr:&fixture_text;};
 void* (*object)(void*)=[](void*)->void*{return &fixture_object;};
 int (*count)(void*)=[](void*){return children;};
 int (*named_frames)(void*,unsigned char)=[](void*,unsigned char own){assert(own);return frame_count;};
 float (*jump_frame)(void*,const HudString*,float)=[](void*,const HudString* s,float){assert(!strcmp(s->data,"Show"));++jumps;return absent?-1.0f:0.0f;};
 void (*play_timeline)(void*,float)=[](void*,float){++plays;};
 float (*animation_tick)(void*)=[](void*){return 4.0f;};
 unsigned char (*animation_playing)(void*)=[](void*){return playing;};
 void (*stop_timeline)(void*,float)=[](void*,float tick){assert(tick==0.0f);playing=0;++stops;};
} g_hud;
static bool dluma_xui_native_frame(void** l,uintptr_t* m){*l=&fixture_object;*m=4;return true;}
static uint64_t dluma_xui_native_manager_generation(uintptr_t){return 7;}
static bool dluma_xui_observe_borrowed_receiver(void*,void*,void*,uint64_t expected,DlumaXuiReceiverObservation* out){
 *out={replace&&expected?9u:8u,7,13,true};return !expected||expected==out->instance_generation;
}
static int dluma_hud_visibility_backend_visit(const char*,const char*,const char*,int (*visit)(void*,void*),void* c){
 ++lookups;return visit(c,&fixture_object);
}
"""
    checks = r"""
int main(){
 assert(dluma_hud_apply_named_checked("HUD","leaf",DLUMA_XUI_ANIMATION,"Show")==1 && lookups==2 && jumps==1 && plays==1);
 replace=true;assert(dluma_hud_apply_named_checked("HUD","leaf",DLUMA_XUI_ANIMATION,"Show")==-4 && jumps==2 && plays==1);
 replace=false;absent=true;assert(dluma_hud_apply_named_checked("HUD","leaf",DLUMA_XUI_ANIMATION,"Show")==-4 && jumps==3 && plays==1);
 children=1;assert(dluma_hud_apply_named_checked("HUD","leaf",DLUMA_XUI_ANIMATION,"Show")==-3 && jumps==3);
 children=0;frame_count=0;assert(dluma_hud_apply_named_checked("HUD","leaf",DLUMA_XUI_ANIMATION,"Show")==-2 && jumps==3);
 uintptr_t methods[132]={}, prototype[60]={}, frames[2]={0,3};
 methods[131]=0x610e60; prototype[0]=(uintptr_t)methods;
 prototype[59]=(uintptr_t)frames; fixture_object[66]=(uintptr_t)prototype;
 absent=false;
 assert(dluma_hud_apply_named_checked("HUD","leaf",DLUMA_XUI_ANIMATION,"Show")==1 && jumps==4 && plays==2);
 fixture_object[60]=(uintptr_t)frames; // An empty local table shadows the template.
 assert(dluma_hud_apply_named_checked("HUD","leaf",DLUMA_XUI_ANIMATION,"Show")==-2 && jumps==4);
 fixture_object[60]=0;frames[1]=8193;
 assert(dluma_hud_apply_named_checked("HUD","leaf",DLUMA_XUI_ANIMATION,"Show")==-2 && jumps==4);
 frames[1]=3;methods[131]=0;
 assert(dluma_hud_apply_named_checked("HUD","leaf",DLUMA_XUI_ANIMATION,"Show")==-2 && jumps==4);
 assert(dluma_hud_apply_named_checked("HUD","leaf",DLUMA_XUI_TEXT_KEY,"&KEY&")==-3 && !writes);
 assert(dluma_hud_apply_named_checked("HUD","leaf",DLUMA_XUI_ANIMATION_STOP,nullptr)==1 && stops==1 && !playing);
 fixture_object[0]=0x91C4F8;
 assert(dluma_hud_apply_named_checked("HUD","leaf",DLUMA_XUI_TEXT_KEY,"&KEY&")==1 && writes==1);
 mismatch=true;assert(dluma_hud_apply_named_checked("HUD","leaf",DLUMA_XUI_TEXT_KEY,"&KEY&")==-4 && writes==2);
 mismatch=false;replace=true;assert(dluma_hud_apply_named_checked("HUD","leaf",DLUMA_XUI_TEXT_KEY,"&KEY&")==-4 && writes==3);

}
"""
    (tmp_path/'test.cpp').write_text(stubs+body[start:end]+checks)
    cmd=tmp_path/'build.cmd'
    cmd.write_text(f'@echo off\ncall "{root / "tools/setup_msvc.bat"}" || exit /b 1\n'
                   'cl /nologo /MT /EHsc /W4 /WX test.cpp || exit /b 1\ntest.exe\nexit /b %errorlevel%\n')
    run=subprocess.run(['cmd.exe','/d','/c',str(cmd)],cwd=tmp_path,capture_output=True,text=True,timeout=90)
    assert run.returncode==0,run.stdout+run.stderr
