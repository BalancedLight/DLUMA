#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "dlw_restart_dialog.h"
#include "dlw_restart_exit.h"
#include "dlw_restart_state.h"

typedef unsigned char BYTE;
typedef uintptr_t ULONG_PTR;
typedef struct {const char *text;} DlumaTtlString;
typedef int (*DlumaGetUIScreenIdFn)(void*,const DlumaTtlString*);
typedef void (*DlumaMenuHideFn)(void*,unsigned char);
typedef ULONG_PTR (*DlumaRestartModalFn)(void*,unsigned,unsigned,const DlumaTtlString*,const DlumaTtlString*,const DlumaTtlString*,const DlumaTtlString*,const DlumaTtlString*);
typedef struct {int (*is_ui_screen_visible)(void*,int);void*(*find_ui_screen)(void*,int);void*(*get_owner_screen)(void*);int (*get_screen_id)(void*);} DlumaEngineState;
typedef int LONG;
#define DLUMA_ARRAY_COUNT(a) (sizeof(a)/sizeof(*(a)))
#define DLUMA_CUSTOM_MAP_TICK_SOURCE_ON_FRAME 1
#define DLUMA_GAME_FRAME_AUTHORITY_STATUS_AUTHORITATIVE 1
#define DLUMA_GAME_FRAME_AUTHORITY_STATUS_OWNERSHIP_LOST 2
#define GetTickCount64() fake_clock
#define dluma_engine_game_frame_authority_status(e,t) authority
#define dluma_engine_game_frame_dispatch_active_on_current_thread(e) dispatch
#define dluma_engine_snapshot_game_frame_authority(e,s) ((void)(s),0)
#define dluma_custom_map_startup_b0_note_authority_failure(r) ((void)0)
#define dluma_stricmp _stricmp
#define dluma_str_copy(d,n,s) strcpy_s(d,n,s)
#define dluma_str_append(d,n,s) strcat_s(d,n,s)
#define dluma_ttl_string_init(d,s) ((d)->text=(s))
#define dluma_atomic_increment(p) (++*(p))
#define dluma_atomic_decrement(p) (--*(p))
static int fake_level,other_level,authority=1,dispatch=1,hides,shows,foreign_owner,linked,layout,fake_nested;
static unsigned hidden_id=1,visible_id=2;
static int options_visible,settings_visible,foreign_options,settings_screen;
static unsigned long long fake_clock;
static void *frontend_level;
static void *table[0x938/8],**fake_owner=table;
static union {uintptr_t align;BYTE data[0x158];} modal;
static DlumaRestartState g_dluma_ui_restart_state;
static DlumaRestartExit g_dluma_restart_exit;
static DlumaRestartReturn g_dluma_restart_options_return;
static DlumaRestartDialog g_dluma_restart_dialog;
static DlumaRestartDelivery g_dluma_restart_delivery;
static unsigned g_dluma_restart_frame,g_dluma_restart_operations_issued;
static int g_dluma_registry_active_calls,g_dluma_registry_hooks_installed=1;
static int g_dluma_registry_hooks_stopping,g_dluma_registry_runtime_disabled,g_dluma_ui_stopping;
static struct {DlumaEngineState engine;unsigned long long active_project_owner_transition_generation;int stop_requested;}g_dluma;
static const char *g_dluma_restart_binding_reason="unqualified";
static void dluma_log_pair(const char*a,const char*b,const char*c){(void)a;(void)b;(void)c;}
static int dluma_ui_restart_diagnostic(const char*s){(void)s;return 0;}
static int dluma_ui_restart_notice_pending(void){return dluma_restart_needs_notice(&g_dluma_ui_restart_state);}
static int dluma_ui_is_mods_registry_screen(void*p){return p==&fake_owner;}
static int dluma_ui_is_loader_settings_screen(void*p){return p==&settings_screen;}
static void *g_dluma_get_object_level(void*p){assert(p==&settings_screen||p==&fake_owner);return &fake_level;}
static int dluma_ui_discord_store_live_frontend_level(void *p){frontend_level=p;return p!=NULL;}
static void *dluma_ui_discord_copy_live_frontend_level(void){return frontend_level;}
static void hide(void*p,unsigned char immediate){assert((p==&fake_owner||p==&settings_screen)&&!immediate);++hides;}
static DlumaMenuHideFn g_dluma_restart_hide_original=hide;
static int lookup(void*p,const DlumaTtlString*n){
    assert(p==&fake_level||p==&other_level);
    if(layout==1 && !strcmp(n->text,"data\\menu\\scr\\MenuInGame.xui"))return (int)hidden_id;
    if(layout==1 && !strcmp(n->text,"MenuInGame.xui"))return (int)visible_id;
    if(fake_nested && !strcmp(n->text,"data\\menu\\scr\\MenuDLUMAModConfig.xui"))return (int)hidden_id;
    if(fake_nested && !strcmp(n->text,"MenuDLUMAModConfig.xui"))return 3;
    return -1;
}
static DlumaGetUIScreenIdFn dluma_ui_get_screen_lookup(DlumaEngineState*e){(void)e;return lookup;}
static int visible(void*p,int id){assert(p==&fake_level);return id==(int)visible_id || (id==3&&fake_nested) || (id==8&&options_visible) || (id==9&&settings_visible);}
static void* find(void*p,int id){return visible(p,id)?(id==8&&foreign_options?(void*)&settings_screen:(void*)&fake_owner):NULL;}
static void* owner_screen(void*p){return p;}
static int screen_id(void*p){assert(p==&fake_owner||p==&settings_screen);return p==&settings_screen?9:8;}
static int dluma_ui_find_main_menu_screen(DlumaEngineState*e,void*p){(void)e;assert(p==&fake_level);return layout==2?(int)visible_id:-1;}
static int dluma_ui_restart_binding(void*p,void**out,int need_link){
    assert(p==&fake_owner);*out=modal.data;return !foreign_owner && need_link==linked;
}
static ULONG_PTR show(void*p,unsigned op,unsigned mode,const DlumaTtlString*t,const DlumaTtlString*q,const DlumaTtlString*ok,const DlumaTtlString*a,const DlumaTtlString*b){
    (void)t;(void)q;(void)ok;(void)a;(void)b;assert(p==&fake_owner&&!mode);
    assert(g_dluma_restart_delivery.pending==1);memcpy(modal.data+0x108,&op,sizeof(op));linked=1;++shows;return 0;
}
#include "lifecycle.inc"

static void fresh(void){
    memset(&g_dluma_restart_exit,0,sizeof(g_dluma_restart_exit));memset(&g_dluma_restart_dialog,0,sizeof(g_dluma_restart_dialog));
    memset(&g_dluma_restart_options_return,0,sizeof(g_dluma_restart_options_return));
    memset(&g_dluma_ui_restart_state,0,sizeof(g_dluma_ui_restart_state));g_dluma_restart_delivery.pending=0;
    assert(dluma_restart_record(&g_dluma_ui_restart_state,0,"off","on",1));
    ++g_dluma.active_project_owner_transition_generation;
    hides=shows=linked=layout=fake_nested=foreign_owner=0;authority=dispatch=1;
    options_visible=settings_visible=foreign_options=0;
    dluma_ui_restart_hide_hook(&fake_owner,0);
    assert(hides==1 && g_dluma_restart_exit.queued && !g_dluma_registry_active_calls);
}
int main(void){
    g_dluma.engine.is_ui_screen_visible=visible;g_dluma.engine.find_ui_screen=find;g_dluma.engine.get_owner_screen=owner_screen;g_dluma.engine.get_screen_id=screen_id;
    table[0x908/8]=(void*)show;
    fresh();++g_dluma.active_project_owner_transition_generation;pump(1);assert(!g_dluma_restart_exit.queued&&!shows);
    fresh();assert(dluma_restart_record(&g_dluma_ui_restart_state,0,"on","off",1));pump(1);assert(!g_dluma_restart_exit.queued&&!shows);
    fresh();layout=1;authority=0;pump(1);authority=1;dispatch=0;pump(1);dispatch=1;pump(0);
    assert(g_dluma_restart_exit.queued&&!shows);layout=0;pump(1);assert(g_dluma_restart_exit.queued&&!shows);
    layout=1;fake_nested=1;pump(1);fake_nested=0;foreign_owner=1;pump(1);assert(g_dluma_restart_exit.queued&&!shows);
    foreign_owner=0;pump(1);pump(1);assert(shows==1&&!g_dluma_restart_exit.queued);
    fresh();layout=2;pump(1);assert(shows==1&&!g_dluma_restart_exit.queued);
    fresh();
    g_dluma_restart_options_return=(DlumaRestartReturn){
        g_dluma.active_project_owner_transition_generation,
        (uintptr_t)&fake_level,(uintptr_t)&fake_owner,8,9};
    dluma_ui_restart_hide_hook(&settings_screen,0);
    assert(hides==2 && g_dluma_restart_exit.destination.owner_screen_id==8);
    assert(!g_dluma_restart_options_return.owner_token);
    ++g_dluma_restart_frame;
    frontend_level=&other_level;
    dluma_ui_restart_tick_body(&other_level);assert(!shows);
    frontend_level=&fake_level;
    pump(1);assert(!shows);
    options_visible=settings_visible=1;pump(1);assert(!shows);
    settings_visible=0;foreign_options=1;pump(1);assert(!shows);
    foreign_options=0;
    dluma_ui_restart_tick_body(&other_level);pump(1);
    assert(shows==1&&!g_dluma_restart_exit.queued);
    fresh();layout=1;fake_clock+=2501;pump(1);
    assert(!g_dluma_restart_exit.queued&&!shows);
    puts("Native Hide queued; stale, hidden and foreign owners deferred; visible aliases and exact Options return presented once");
    return 0;
}

