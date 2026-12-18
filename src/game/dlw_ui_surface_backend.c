#include "../dlw_common.h"
#include "../dlw_path_security.h"
#include "../dlw_lua_project_exit.h"
#include "../dlw_frontend_policy.h"
#include "dlw_hud_surface_backend.h"
#include "dlw_hud_visibility_service.h"

#define SURFACE_LIMIT 4U
#define SURFACE_EDGE_LIMIT 2048U
#define SURFACE_DEBUG_DOTS 32U
typedef struct SurfaceString { const char *data; unsigned size, capacity; } SurfaceString;
typedef struct SurfaceVec3 { float x, y, z; } SurfaceVec3;
typedef int (__fastcall *RegisterScreen)(void *, const SurfaceString *, unsigned, int, unsigned char, const SurfaceString *, unsigned);
typedef void *(__fastcall *ScreenFn)(void *, int);
typedef void *(__fastcall *FindElement)(void *, const SurfaceString *, unsigned char);
typedef void *(__fastcall *GetOwner)(void *);
typedef int (__fastcall *GetScreenId)(void *);
typedef const SurfaceString *(__fastcall *GetScript)(void *);
typedef void (__fastcall *ScreenShow)(void *, int, void *);
typedef void (__fastcall *ScreenHide)(void *, int);
typedef unsigned char (__fastcall *ScreenUnregister)(void *, int);
typedef void *(__fastcall *TextureCreate)(void *, const SurfaceString *, int, int, unsigned, unsigned char, unsigned);
typedef void (__fastcall *TextureUpdate)(void *, void *, const void *, int, unsigned, int, unsigned, unsigned, unsigned, unsigned, unsigned);
typedef unsigned char (__fastcall *TextureRelease)(void *, void *);
typedef void (__fastcall *LoadUiTexture)(void *, const SurfaceString *, const SurfaceString *, int, int, int, int, int, int, int, int, unsigned char, SurfaceString *);
typedef int (__fastcall *UnloadUiTexture)(void *, const SurfaceString *);
typedef unsigned char (__fastcall *UiTextureLoaded)(void *, const SurfaceString *);
typedef unsigned char (__fastcall *SetImageTexture)(void *, const SurfaceString *);
typedef void (__fastcall *SetPos)(void *, const SurfaceVec3 *);
typedef void (__fastcall *SetSize)(void *, float);
typedef unsigned char (__fastcall *IsVisible)(void *);
typedef void (__fastcall *SetVisible)(void *, unsigned char);
typedef int (__fastcall *Lookup)(void *, const SurfaceString *);

typedef struct SurfaceSlot {
    uint64_t owner; uint32_t generation, width, height, edge, mask;
    void *image, *texture; unsigned char *pixels;
    char name[64], actual[128], alias[64];
    float x, y, draw_width, draw_height;
    float applied_x,applied_y,applied_width,applied_height;
    ULONGLONG last_ready_check;
    unsigned char registered, ready, bound, visible, orphan, uploaded, diagnostic;
    unsigned char layout_applied,visibility_applied,applied_visible;
} SurfaceSlot;
typedef struct SurfaceState {
    HMODULE engine, game; void *level, *root, *stock_root; int screen_id;
    uint32_t generation; unsigned char shown, orphan_scene;
    uint64_t debug_owner; uint32_t debug_generation; unsigned char debug_visible,debug_bound;
    float debug_x,debug_y; void *debug_dots[SURFACE_DEBUG_DOTS];
    SurfaceSlot slots[SURFACE_LIMIT];
    RegisterScreen reg; ScreenFn load, find_screen; FindElement find_element; GetOwner get_owner;
    GetScreenId get_id; GetScript get_script; ScreenShow show; ScreenHide hide; ScreenUnregister unregister;
    TextureCreate create_texture; TextureUpdate update_texture; TextureRelease release_texture;
    LoadUiTexture load_ui; UnloadUiTexture unload_ui; UiTextureLoaded loaded;
    SetImageTexture set_texture; SetPos position; SetSize width, height;
    Lookup lookup; IsVisible is_visible; SetVisible set_visible;
} SurfaceState;
static SurfaceState g_surface;
static struct {
    HMODULE engine,game; void *level; uint32_t generation;
    ULONGLONG checked_at; unsigned char checked,valid;
} g_surface_profile;
static unsigned g_surface_create_stage,g_surface_refresh_stage;
static void create_stage(unsigned stage,const char *message) {
    if(g_surface_create_stage!=stage) { g_surface_create_stage=stage; dluma_log_pair(stage?"WARN":"INFO","hud_surface_create",message); }
}
static void bind_stage(SurfaceSlot *s,unsigned char stage,const char *message) {
    if(s && s->diagnostic!=stage) { s->diagnostic=stage; dluma_log_pair(stage==4?"INFO":"WARN","hud_surface_bind",message); }
}
static void refresh_stage(unsigned stage,const char *message) {
    if(g_surface_refresh_stage!=stage) { g_surface_refresh_stage=stage; dluma_log_pair(stage?"WARN":"INFO","hud_surface_screen",message); }
}
static const char *const g_images[4] = {"I_DLUMASurface0", "I_DLUMASurface1", "I_DLUMASurface2", "I_DLUMASurface3"};
static const char *const g_names[4] = {"dluma_surface_0", "dluma_surface_1", "dluma_surface_2", "dluma_surface_3"};
static const char *const g_aliases[4] = {"dluma_surface_ui_0", "dluma_surface_ui_1", "dluma_surface_ui_2", "dluma_surface_ui_3"};
static SurfaceString view(const char *s) { SurfaceString result; result.data=s; result.size=(unsigned)strlen(s); result.capacity=result.size; return result; }
static SurfaceSlot *slot(uint64_t owner, uint32_t generation) {
    unsigned i; for (i=0;i<SURFACE_LIMIT;i++) if (g_surface.slots[i].owner==owner && g_surface.slots[i].generation==generation) return &g_surface.slots[i]; return 0;
}
static int current_level(void **out) {
    char name[512]; ULONG_PTR vt=0;
    if (!out || !dluma_engine_game_frame_dispatch_active_on_current_thread(&g_dluma.engine)) return 0;
    *out=0; return dluma_engine_query_session_level_identity(&g_dluma.engine,name,sizeof(name),out,&vt) && *out;
}
static int module_hash(HMODULE module, const char *expected) {
    WCHAR path[DLUMA_MAX_WPATH]; char hash[DLUMA_SHA256_HEX_CAPACITY];
    return module && dluma_get_module_path_checked(module,path,DLUMA_ARRAY_COUNT(path)) &&
        dluma_sha256_file_hex(path,64ULL*1024ULL*1024ULL,hash) && !dluma_stricmp(hash,expected);
}
static int initialize(void *level,uint32_t generation) {
    static const unsigned char create_code[] = {0x48,0x83,0xec,0x68,0x48,0x8b,0x02,0x48,0x8d,0x15,0x73,0xb1,0x5c,0x00,0x48,0x8d,0x0d,0xcb,0x2e,0x8b,0x00,0x48,0x85,0xc0,0x48,0x0f,0x45,0xd0,0x33,0xc0};
    static const unsigned char update_code[] = {0x48,0x83,0xec,0x68,0x8b,0x84,0x24,0xc0,0x00,0x00,0x00,0x48,0x8d,0x0d,0x5e,0x2e,0x8b,0x00,0x89,0x44,0x24,0x50,0x8b,0x84,0x24,0xb8,0x00,0x00,0x00};
    static const unsigned char release_code[] = {0x48,0x8d,0x0d,0xa9,0x46,0x8b,0x00,0xe9,0x84,0x26,0x51,0x00,0xcc,0xcc,0xcc,0xcc};
    HMODULE e=GetModuleHandleW(L"engine_x64_rwdi.dll"), g=GetModuleHandleW(L"gamedll_x64_rwdi.dll");
    BYTE *eb=(BYTE *)e, *gb=(BYTE *)g; void **vt;
    ULONGLONG now=GetTickCount64();
    if(!g_surface_profile.checked || g_surface_profile.engine!=e || g_surface_profile.game!=g ||
       g_surface_profile.level!=level || g_surface_profile.generation!=generation ||
       (!g_surface_profile.valid && (now<g_surface_profile.checked_at || now-g_surface_profile.checked_at>=5000U))) {
        g_surface_profile.checked=0; g_surface_profile.valid=0;
        g_surface_profile.engine=e; g_surface_profile.game=g; g_surface_profile.level=level;
        g_surface_profile.generation=generation; g_surface_profile.checked_at=now;
        g_surface_profile.valid=(unsigned char)(module_hash(e,"A18CA1103614947AE7FF956C6852F45123B440563A967D9E1E496C42FA574A3C") &&
            module_hash(g,"CBC7DD7923778936341CDFB755474A0C714079D910849DF16FFC5EC88A103B95"));
        g_surface_profile.checked=1;
    }
    if(!g_surface_profile.valid) { create_stage(2,"unsupported_module_identity"); return 0; }
    if (!dluma_is_readable(level,sizeof(void *)) || !dluma_is_readable(eb+0x29c1c0,sizeof(create_code)) || !dluma_is_readable(eb+0x29c230,sizeof(update_code)) || !dluma_is_readable(eb+0x29a9f0,sizeof(release_code))) { create_stage(3,"native_profile_unreadable"); return 0; }
    vt=*(void ***)level;
    if (vt!=(void **)(gb+0x1581c98) || !dluma_is_readable(vt+133,sizeof(void *)) || vt[133]!=gb+0x1481a0 ||
        memcmp(gb+0x1481a0,"\x33\xc0\xc3",3) || memcmp(eb+0x29c1c0,create_code,sizeof(create_code)) || memcmp(eb+0x29c230,update_code,sizeof(update_code)) || memcmp(eb+0x29a9f0,release_code,sizeof(release_code))) { create_stage(3,"native_profile_mismatch"); return 0; }
#define GET(field,type,name) g_surface.field=(type)GetProcAddress(e,name); if (!g_surface.field) { create_stage(4,"missing_engine_export"); return 0; }
    GET(reg,RegisterScreen,"?RegisterUIScreen@ILevel@@QEAAHAEBV?$string_base@D@ttl@@HH_N0H@Z");
    GET(load,ScreenFn,"?LoadUIScreen@ILevel@@QEAAPEAVIUIScreen@@H@Z");
    GET(find_screen,ScreenFn,"?FindUiScreen@ILevel@@QEBAPEAVIUIElement@@H@Z");
    GET(find_element,FindElement,"?FindElement@IUIElement@@QEAAPEAV1@AEBV?$string_base@D@ttl@@_N@Z");
    GET(get_owner,GetOwner,"?GetOwnerScreen@IUIElement@@QEBAPEAVIUIScreen@@XZ");
    GET(get_id,GetScreenId,"?GetScreenId@IUIScreen@@QEBAHXZ");
    GET(get_script,GetScript,"?GetScriptName@IUIScreen@@QEAAAEBV?$string_base@D@ttl@@XZ");
    GET(show,ScreenShow,"?ShowUIScreen@ILevel@@QEAAXHPEAVIUIData@@@Z");
    GET(hide,ScreenHide,"?HideUIScreen@ILevel@@QEAAXH@Z");
    GET(unregister,ScreenUnregister,"?UnRegisterUIScreen@ILevel@@QEAA_NH@Z");
    GET(load_ui,LoadUiTexture,"?LoadUITexture@ILevel@@QEAAXAEBV?$string_base@D@ttl@@0HHHHHHHH_NV23@@Z");
    GET(unload_ui,UnloadUiTexture,"?UnloadUITexture@ILevel@@QEAAHAEBV?$string_base@D@ttl@@@Z");
    GET(loaded,UiTextureLoaded,"?IsUITextureLoaded@ILevel@@QEAA_NAEBV?$string_base@D@ttl@@@Z");
    GET(set_texture,SetImageTexture,"?SetTexture@IUIImage@@QEAA_NAEBV?$string_base@D@ttl@@@Z");
    GET(position,SetPos,"?SetRelativePos@IUIElement@@QEAAXAEBVvec3@@@Z");
    GET(width,SetSize,"?SetSizeX@IUIElement@@QEAAXM@Z");
    GET(height,SetSize,"?SetSizeY@IUIElement@@QEAAXM@Z");
    GET(lookup,Lookup,"?GetUIScreenIdByScriptName@ILevel@@QEAAHAEBV?$string_base@D@ttl@@@Z");
    GET(is_visible,IsVisible,"?IsVisible@IUIElement@@QEBA_NXZ");
    GET(set_visible,SetVisible,"?SetVisible@IUIElement@@QEAAX_N@Z");
#undef GET
    g_surface.engine=e; g_surface.game=g; g_surface.level=level;
    g_surface.create_texture=(TextureCreate)(eb+0x29c1c0); g_surface.update_texture=(TextureUpdate)(eb+0x29c230); g_surface.release_texture=(TextureRelease)(eb+0x29a9f0);
    return 1;
}
static int refresh(void) {
    void *root,*owner; const SurfaceString *script; char text[512]; const char *base; unsigned i;
    root=g_surface.find_screen(g_surface.level,g_surface.screen_id); if (!root) { g_surface.root=0; refresh_stage(1,"screen_not_found"); return 0; }
    owner=g_surface.get_owner(root); if (!owner || g_surface.get_id(owner)!=g_surface.screen_id) { refresh_stage(2,"screen_owner_mismatch"); return 0; }
    script=g_surface.get_script(owner); if (!script || !script->data || !script->size || script->size>=sizeof(text)) { refresh_stage(3,"screen_script_unavailable"); return 0; }
    memcpy(text,script->data,script->size); text[script->size]=0; base=text;
    for (i=0;text[i];i++) if (text[i]=='/' || text[i]=='\\') base=text+i+1;
    if (dluma_stricmp(base,"DLUMA_SurfaceCanvas") && dluma_stricmp(base,"DLUMA_SurfaceCanvas.xui")) { refresh_stage(4,"screen_script_mismatch"); return 0; }
    if (g_surface.root!=root) {
        g_surface.root=root; g_surface.shown=0;
        for(i=0;i<SURFACE_LIMIT;i++) { g_surface.slots[i].image=0; g_surface.slots[i].bound=0; g_surface.slots[i].layout_applied=0; g_surface.slots[i].visibility_applied=0; }
        memset(g_surface.debug_dots,0,sizeof(g_surface.debug_dots)); g_surface.debug_bound=0;
    }
    for(i=0;i<SURFACE_LIMIT;i++) if (g_surface.slots[i].owner) {
        SurfaceString id=view(g_images[i]); void *image=g_surface.find_element(root,&id,1);
        if (g_surface.slots[i].image!=image) {
            if(image) g_surface.set_visible(image,0);
            g_surface.slots[i].image=image; g_surface.slots[i].bound=0;
            g_surface.slots[i].layout_applied=0; g_surface.slots[i].visibility_applied=0;
        }
        if(!image && !g_surface.slots[i].orphan) bind_stage(&g_surface.slots[i],3,"screen_or_image_missing");
    }
    refresh_stage(0,"ready");
    return 1;
}
static void stock(uint32_t mask) {
    dluma_hud_visibility_surface_mask(mask);
}
static uint32_t combined_mask(void) { uint32_t mask=0; unsigned i; if(!g_surface.shown) return 0; for(i=0;i<4;i++) if(g_surface.slots[i].owner && g_surface.slots[i].visible && g_surface.slots[i].bound) mask|=g_surface.slots[i].mask; return mask; }
static void apply_layout(SurfaceSlot *s) {
    if(!s->layout_applied || s->x!=s->applied_x || s->y!=s->applied_y ||
       s->draw_width!=s->applied_width || s->draw_height!=s->applied_height) {
        SurfaceVec3 p={s->x,s->y,0};
        g_surface.width(s->image,s->draw_width); g_surface.height(s->image,s->draw_height); g_surface.position(s->image,&p);
        s->applied_x=s->x; s->applied_y=s->y; s->applied_width=s->draw_width; s->applied_height=s->draw_height; s->layout_applied=1;
    }
}
static void apply_visibility(SurfaceSlot *s) {
    if(!s->visibility_applied || s->applied_visible!=s->visible) {
        g_surface.set_visible(s->image,s->visible); s->applied_visible=s->visible; s->visibility_applied=1;
    }
}
/* The alias and upload survive a screen-root replacement. Rebind using the
 * saved texture, then place the image before exposing it. */
static int ensure_bound(SurfaceSlot *s,void *level) {
    SurfaceString alias,actual,material; ULONGLONG now;
    if(!s || !s->uploaded || !s->image) return 0;
    alias=view(s->alias); actual=view(s->actual); now=GetTickCount64();
    if(s->registered && s->ready && (now<s->last_ready_check || now-s->last_ready_check>=1000U)) {
        s->last_ready_check=now;
        if(!g_surface.loaded(level,&alias)) {
            g_surface.set_visible(s->image,0); s->visibility_applied=0;
            s->registered=0; s->ready=0; s->bound=0;
        }
    }
    if(!s->registered) {
        memset(&material,0,sizeof(material));
        /* A native exception can occur after partial registration. Mark the
         * alias first and poll its status rather than submitting a duplicate. */
        s->registered=1;
        g_surface.load_ui(level,&alias,&actual,(int)s->edge,(int)s->edge,0,0,(int)s->width,(int)s->height,0,0,0,&material);
    }
    if(!s->ready) {
        if(!g_surface.loaded(level,&alias)) { bind_stage(s,1,"waiting_for_texture"); return 0; }
        s->ready=1; s->last_ready_check=now;
    }
    if(!s->bound) {
        /* A replaced image can already be part of a visible screen. Hide it
         * until the correct texture, dimensions, and position are installed. */
        g_surface.set_visible(s->image,0); s->visibility_applied=0;
        s->bound=g_surface.set_texture(s->image,&alias)!=0;
        if(!s->bound) { bind_stage(s,2,"image_binding_failed"); return 0; }
        s->layout_applied=0; s->visibility_applied=0;
    }
    apply_layout(s); apply_visibility(s); bind_stage(s,4,"ready"); return 1;
}
static void screen_visibility(void) {
    unsigned i; int visible=g_surface.debug_visible && g_surface.debug_bound;
    for(i=0;i<4;i++) if(g_surface.slots[i].owner && g_surface.slots[i].visible && g_surface.slots[i].bound) visible=1;
    if(visible && !g_surface.shown) { g_surface.show(g_surface.level,g_surface.screen_id,0); g_surface.shown=1; }
    else if(!visible && g_surface.shown) { g_surface.hide(g_surface.level,g_surface.screen_id); g_surface.shown=0; }
}
static void abandon_empty(void *level) {
    unsigned i;
    for(i=0;i<4;i++) if(g_surface.slots[i].owner) return;
    if(level && level==g_surface.level && g_surface.screen_id>=0 && g_surface.unregister)
        (void)g_surface.unregister(level,g_surface.screen_id);
    memset(&g_surface,0,sizeof(g_surface));
}
int dluma_hud_backend_available(void) {
    return dluma_frontend_run_active() &&
        dluma_engine_game_frame_dispatch_active_on_current_thread(&g_dluma.engine);
}
int dluma_hud_backend_create(uint64_t owner,uint32_t width,uint32_t height,uint32_t generation) {
    SurfaceSlot *s=0; unsigned i; uint32_t edge=1; void *level=0; SurfaceString path,empty,name; const char *actual;
    if(!dluma_hud_backend_available() || !owner || !generation || !width || !height || width>SURFACE_EDGE_LIMIT || height>SURFACE_EDGE_LIMIT || !current_level(&level)) { create_stage(1,"owner_or_frame_unavailable"); return 0; }
    s=slot(owner,generation); if(s) { if(!s->orphan || !dluma_hud_backend_destroy(owner,generation)) return 0; s=0; }
    while(edge<width || edge<height) edge*=2;
    __try {
        if (g_surface.level && (g_surface.level!=level || g_surface.generation!=generation)) { create_stage(10,"prior_surface_pending_retirement"); return 0; }
        if (!g_surface.level) {
            if(!initialize(level,generation)) { memset(&g_surface,0,sizeof(g_surface)); return 0; }
            g_surface.generation=generation; path=view("DLUMA_SurfaceCanvas.xui"); empty=view("");
            g_surface.screen_id=g_surface.reg(level,&path,0,0,0,&empty,0xffffffffu);
            if(g_surface.screen_id<0) { create_stage(5,"screen_registration_failed"); memset(&g_surface,0,sizeof(g_surface)); return 0; }
            g_surface.orphan_scene=1;
            if(!g_surface.load(level,g_surface.screen_id)) { create_stage(6,"screen_load_failed"); abandon_empty(level); return 0; }
        }
        for(i=0;i<4 && g_surface.slots[i].owner;i++) {} if(i==4) { create_stage(11,"surface_slots_full"); return 0; }
        s=&g_surface.slots[i]; memset(s,0,sizeof(*s)); s->owner=owner; s->generation=generation; s->width=width; s->height=height; s->edge=edge; s->orphan=1;
        dluma_str_copy(s->name,sizeof(s->name),g_names[i]); dluma_str_copy(s->alias,sizeof(s->alias),g_aliases[i]);
        s->pixels=(unsigned char *)dluma_alloc((SIZE_T)edge*edge*4); if(!s->pixels) { create_stage(12,"pixel_allocation_failed"); memset(s,0,sizeof(*s)); abandon_empty(level); return 0; }
        memset(s->pixels,0,(SIZE_T)edge*edge*4); name=view(s->name); s->texture=g_surface.create_texture(0,&name,(int)edge,(int)edge,1,0,2);
        if(!s->texture || !dluma_is_readable(s->texture,0x68) ||
           !*(void **)((BYTE *)s->texture+0x08)) { create_stage(7,"texture_create_failed"); dluma_hud_backend_destroy(owner,generation); return 0; }
        actual=*(const char **)((BYTE *)s->texture+0x60);
        if(!actual) { create_stage(13,"texture_name_missing"); dluma_hud_backend_destroy(owner,generation); return 0; }
        { unsigned j; int terminated=0;
          for(j=0;j+1<sizeof(s->actual);j++) {
              if(!dluma_is_readable(actual+j,1)) break;
              s->actual[j]=actual[j];
              if(!s->actual[j]) { terminated=1; break; }
          }
          if(!terminated || !j || j<strlen(s->name) || memcmp(s->actual,s->name,strlen(s->name))) { create_stage(13,"texture_name_invalid"); dluma_hud_backend_destroy(owner,generation); return 0; } }
        s->draw_width=960; s->draw_height=720; s->x=160;
        /* A registered scene can finish loading after this callback. Keep the
         * owner and texture alive so the frame pump can bind it when ready. */
        if(!refresh() || !s->image) create_stage(8,"waiting_for_screen_or_image");
        else create_stage(0,"ready");
        s->orphan=0; g_surface.orphan_scene=0; return 1;
    } __except(1) { create_stage(9,"native_fault"); if(s && s->owner==owner) (void)dluma_hud_backend_destroy(owner,generation); return 0; }
}
int dluma_hud_backend_update(uint64_t owner,uint32_t generation,const uint8_t *rgba,size_t bytes,uint32_t stride) {
    SurfaceSlot *s; void *level=0; unsigned y; int changed;
    if(!dluma_hud_backend_available() || !(s=slot(owner,generation)) || !rgba || stride<s->width*4 || (size_t)stride>SIZE_MAX/s->height || bytes<(size_t)stride*s->height || !current_level(&level) || level!=g_surface.level) return 0;
    __try {
        changed=!s->uploaded;
        if(!changed) for(y=0;y<s->height;y++) if(memcmp(s->pixels+(size_t)y*s->edge*4,rgba+(size_t)y*stride,(size_t)s->width*4)) { changed=1; break; }
        if(changed) {
            for(y=0;y<s->height;y++) memcpy(s->pixels+(size_t)y*s->edge*4,rgba+(size_t)y*stride,(size_t)s->width*4);
            g_surface.update_texture(0,s->texture,s->pixels,0,0,0,0,s->edge,s->edge,s->edge*4,32); s->uploaded=1;
        }
        if(!refresh() || !s->image) { bind_stage(s,3,"screen_or_image_missing"); stock(0); return 0; }
        if(!ensure_bound(s,level)) { screen_visibility(); stock(combined_mask()); return 0; }
        screen_visibility();
        stock(combined_mask()); return 1;
    } __except(1) { bind_stage(s,5,"native_update_fault"); return 0; }
}
int dluma_hud_backend_layout(uint64_t owner,uint32_t generation,float x,float y,float width,float height) {
    SurfaceSlot *s; void *level=0;
    if(!dluma_hud_backend_available() || !(s=slot(owner,generation)) || !(x>=-8192 && x<=8192 && y>=-8192 && y<=8192 && width>0 && width<=8192 && height>0 && height<=8192) || !current_level(&level) || level!=g_surface.level) return 0;
    s->x=x; s->y=y; s->draw_width=width; s->draw_height=height;
    __try { if(refresh() && s->image && s->uploaded && ensure_bound(s,level)) { screen_visibility(); stock(combined_mask()); } } __except(1) { bind_stage(s,6,"native_layout_fault"); return 0; }
    return 1;
}
int dluma_hud_backend_visibility(uint64_t owner,uint32_t generation,int visible) {
    SurfaceSlot *s; void *level=0; if(!dluma_hud_backend_available() || !(s=slot(owner,generation)) || !current_level(&level) || level!=g_surface.level) return 0;
    s->visible=!!visible; __try { if(refresh()) { if(s->image && s->uploaded) (void)ensure_bound(s,level); screen_visibility(); stock(combined_mask()); } else stock(0); } __except(1) { bind_stage(s,7,"native_visibility_fault"); return 0; } return 1;
}
int dluma_hud_backend_suppress(uint64_t owner,uint32_t generation,uint32_t mask) {
    SurfaceSlot *s; void *level=0; if(!dluma_hud_backend_available() || !(s=slot(owner,generation)) || (mask & ~63u) || !current_level(&level) || level!=g_surface.level) return 0;
    s->mask=mask; __try { stock(combined_mask()); } __except(1) { return 0; } return 1;
}
int dluma_hud_backend_debug_line(uint64_t owner,uint32_t generation,int visible,float x,float y) {
    void *level=0,*dots[SURFACE_DEBUG_DOTS]; unsigned i; int changed=0;
    char id[]="I_DLUMADebug00";
    if(!dluma_hud_backend_available() || !slot(owner,generation) ||
       !current_level(&level) || level!=g_surface.level ||
       (g_surface.debug_owner && (g_surface.debug_owner!=owner || g_surface.debug_generation!=generation))) return 0;
    if(visible && !(x>=0.0f && x<=1280.0f && y>=0.0f && y<=720.0f)) return 0;
    if(!visible && !g_surface.debug_visible) { g_surface.debug_owner=0; g_surface.debug_generation=0; return 1; }
    __try {
        if(!refresh()) return 0;
        for(i=0;i<SURFACE_DEBUG_DOTS;i++) {
            SurfaceString name; id[12]=(char)('0'+i/10U); id[13]=(char)('0'+i%10U);
            name=view(id); dots[i]=g_surface.find_element(g_surface.root,&name,1);
            if(dots[i]!=g_surface.debug_dots[i]) changed=1;
        }
        if(visible) {
            for(i=0;i<SURFACE_DEBUG_DOTS;i++) if(!dots[i]) break;
            if(i!=SURFACE_DEBUG_DOTS) {
                for(i=0;i<SURFACE_DEBUG_DOTS;i++) if(dots[i]) g_surface.set_visible(dots[i],0);
                g_surface.debug_visible=g_surface.debug_bound=0; g_surface.debug_owner=0; g_surface.debug_generation=0;
                screen_visibility(); return 0;
            }
            changed=changed || !g_surface.debug_visible || !g_surface.debug_bound ||
                g_surface.debug_x!=x || g_surface.debug_y!=y;
            if(changed) for(i=0;i<SURFACE_DEBUG_DOTS;i++) {
                float t=(float)i/(float)(SURFACE_DEBUG_DOTS-1U);
                SurfaceVec3 point={640.0f+(x-640.0f)*t-1.5f,720.0f+(y-720.0f)*t-1.5f,0};
                g_surface.position(dots[i],&point); g_surface.set_visible(dots[i],1);
            }
            memcpy(g_surface.debug_dots,dots,sizeof(dots));
            g_surface.debug_owner=owner; g_surface.debug_generation=generation;
            g_surface.debug_x=x; g_surface.debug_y=y; g_surface.debug_bound=g_surface.debug_visible=1;
        } else {
            for(i=0;i<SURFACE_DEBUG_DOTS;i++) if(dots[i]) g_surface.set_visible(dots[i],0);
            memset(g_surface.debug_dots,0,sizeof(g_surface.debug_dots));
            g_surface.debug_visible=g_surface.debug_bound=0; g_surface.debug_owner=0; g_surface.debug_generation=0;
        }
        screen_visibility(); stock(combined_mask()); return 1;
    } __except(1) {
        /* Some dots may already have been changed. Keep ownership so a later
         * frame can retry hiding or rebinding them through a fresh lookup. */
        g_surface.debug_owner=owner; g_surface.debug_generation=generation;
        g_surface.debug_visible=1; g_surface.debug_bound=0; return 0;
    }
}
int dluma_hud_backend_destroy(uint64_t owner,uint32_t generation) {
    SurfaceSlot *s; void *level=0; int same,engine_live,has_level; unsigned i,remaining=0;
    if(!(s=slot(owner,generation))) return 1;
    if(!dluma_engine_game_frame_dispatch_active_on_current_thread(&g_dluma.engine)) return 0;
    engine_live=GetModuleHandleW(L"engine_x64_rwdi.dll")==g_surface.engine;
    has_level=current_level(&level);
    for(i=0;i<4;i++) if(g_surface.slots[i].owner && &g_surface.slots[i]!=s) remaining++;
    if(engine_live && !has_level) {
        if(!remaining) stock(0);
        return 0;
    }
    same=has_level && level==g_surface.level &&
        dluma_lua_runtime_current_map_generation()==g_surface.generation;
    __try {
        int valid_screen=same && refresh();
        if(valid_screen && s->image) g_surface.set_visible(s->image,0);
        if(g_surface.debug_owner==owner && g_surface.debug_generation==generation) {
            if(valid_screen) {
                char id[]="I_DLUMADebug00";
                for(i=0;i<SURFACE_DEBUG_DOTS;i++) {
                    SurfaceString name; void *dot; id[12]=(char)('0'+i/10U); id[13]=(char)('0'+i%10U);
                    name=view(id); dot=g_surface.find_element(g_surface.root,&name,1);
                    if(dot) g_surface.set_visible(dot,0);
                }
            }
            g_surface.debug_visible=g_surface.debug_bound=0; g_surface.debug_owner=0; g_surface.debug_generation=0;
            memset(g_surface.debug_dots,0,sizeof(g_surface.debug_dots));
        }
        s->visible=0;
        if(same) { if(valid_screen) screen_visibility(); stock(valid_screen?combined_mask():0); }
        else if(!remaining) stock(0);
        if(same && s->registered) { SurfaceString alias=view(s->alias); (void)g_surface.unload_ui(level,&alias); s->registered=0; }
        if(engine_live && s->texture) { (void)g_surface.release_texture(0,s->texture); s->texture=0; }
        if(!remaining && same) {
            if(valid_screen && g_surface.shown) { g_surface.hide(level,g_surface.screen_id); g_surface.shown=0; }
            (void)g_surface.unregister(level,g_surface.screen_id);
        }
    } __except(1) { return 0; }
    dluma_free(s->pixels); memset(s,0,sizeof(*s));
    if(!remaining) memset(&g_surface,0,sizeof(g_surface));
    return 1;
}
void dluma_hud_backend_pump(void) {
    unsigned i, remaining=0; void *level=0;
    if(!dluma_engine_game_frame_dispatch_active_on_current_thread(&g_dluma.engine)) return;
    for(i=0;i<4;i++) if(g_surface.slots[i].owner && g_surface.slots[i].orphan)
        (void)dluma_hud_backend_destroy(g_surface.slots[i].owner,g_surface.slots[i].generation);
    for(i=0;i<4;i++) if(g_surface.slots[i].owner) remaining++;
    if(remaining && dluma_hud_backend_available() && current_level(&level) &&
       level==g_surface.level && dluma_lua_runtime_current_map_generation()==g_surface.generation) {
        __try {
            if(refresh()) {
                for(i=0;i<4;i++) if(g_surface.slots[i].owner && !g_surface.slots[i].orphan && g_surface.slots[i].uploaded)
                    (void)ensure_bound(&g_surface.slots[i],level);
                if(g_surface_create_stage==8U)
                    for(i=0;i<4;i++) if(g_surface.slots[i].owner && g_surface.slots[i].image) { create_stage(0,"ready"); break; }
                screen_visibility(); stock(combined_mask());
            }
        } __except(1) { create_stage(14,"native_pump_fault"); }
    }
    if(g_surface.orphan_scene && !remaining && current_level(&level)) {
        if(level==g_surface.level &&
           dluma_lua_runtime_current_map_generation()==g_surface.generation) {
            __try { abandon_empty(level); } __except(1) {}
        }
        else memset(&g_surface,0,sizeof(g_surface));
    }
}
