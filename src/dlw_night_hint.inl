#include "game/dlw_hud_visibility_backend.h"

/* A dedicated, noninteractive HUD notification. The selected level owns
 * its screen. Never retain a native element across game frames. */
typedef struct DlumaNightHint {
    char text[1024];
    unsigned int generation;
    ULONGLONG started, closing, last_check;
    float width;
    void* level;
    int screen;
    int visible;
} DlumaNightHint;
static DlumaNightHint g_night_hint;

int dluma_ui_encounter_hint(uint32_t generation, DlumaStringView message)
{
    DlumaNightHint *h=&g_night_hint;
    if (message.size>=sizeof(h->text) || (message.size && !message.data)) return 0;
    if (!message.size) {
        if (generation==h->generation) {
            if (h->visible==1 && h->started && !h->closing)
                h->closing=GetTickCount64();
            else if (!h->closing) h->text[0]=0;
        }
        return 1;
    }
    if (generation!=h->generation) {
        memset(h,0,sizeof(*h)); h->screen=-1; h->generation=generation;
    }
    memcpy(h->text,message.data,(SIZE_T)message.size);
    h->text[message.size]=0;
    h->started=h->closing=h->last_check=0;
    h->width=0;
    return 1;
}

static DlumaPauseWarning g_inventory_warning;

/* Text metrics can be unavailable while the HUD is being reconstructed.
 * Sizing is optional. Always show the authored rail even without metrics. */
static void dluma_ui_hint_size(DlumaNightHint* h,void* root,void* group,void* label,float reveal)
{
    if (!g_dluma_main_menu_set_relative_pos || !g_dluma_main_menu_get_size_x ||
        !g_dluma_main_menu_get_text_extent_real || !g_dluma_main_menu_set_size_x) return;
    __try {
        void* rail=dluma_ui_find_required_child(root,"G_HintRail");
        void* bg=dluma_ui_find_required_child(root,"I_HintBackground");
        void* icon=dluma_ui_find_required_child(root,"I_HintIcon");
        if (rail && bg && icon) {
            const float available=g_dluma_main_menu_get_size_x(rail);
            const float unit=g_dluma_main_menu_get_size_x(icon);
            if (g_dluma_set_hint_opacity) {
                g_dluma_set_hint_opacity(label,dluma_hint_label_alpha(reveal));
                g_dluma_set_hint_opacity(icon,reveal<0.2f ? reveal*5.0f : 1.0f);
                g_dluma_set_hint_opacity(bg,0.8f*reveal);
            } else dluma_ui_set_element_visible(label,reveal>=0.95f);
            if (available>0 && available<16384 && unit>0 && unit<available) {
                DlumaUiVec3 p;
                float width;
                if (!h->width || reveal>=1.0f) {
                    DlumaUiVec3 extent;
                    if (g_dluma_main_menu_get_text_extent_real(label,&extent)==&extent &&
                        extent.x>0 && extent.x<16384)
                        h->width=extent.x+unit*1.75f;
                }
                width=h->width>0 ? h->width : unit*12.0f;
                if (width>available) width=available;
                width=unit+(width-unit)*reveal;
                g_dluma_main_menu_set_size_x(bg,width);
                p.x=(available-width)*0.5f; p.y=0; p.z=0;
                g_dluma_main_menu_set_relative_pos(group,&p);
            }
        }
    } __except(1) {
        dluma_log_pair("WARN","night_hint","using_authored_size");
    }
}

/* Keep inventory on its own menu level. A gameplay overlay can sit
 * behind the opaque inventory and its separate screen stack. */
static DlumaNightHint g_idle_layer;
static void dluma_ui_notice_tick(DlumaNightHint *h,void *level,ULONGLONG now,int inventory)
{
    DlumaEngineState *e=&g_dluma.engine;
    int paused=0, mode;
    void *root,*label,*group,*warning,*game;
    DlumaTtlString name,skin;
    const char* volatile stage="pause";
    if (inventory && g_inventory_warning.generation!=h->generation) {
        memset(h,0,sizeof(*h));
        h->screen=-1;
        h->generation=g_inventory_warning.generation;
    }
    if (!h->generation || (!h->visible && !h->text[0] && !inventory)) return;
    if (!level || !e->register_ui_screen || !e->load_ui_screen || !e->find_ui_screen ||
        !e->show_ui_screen || !e->hide_ui_screen || !g_dluma_set_text_element_text ||
        !e->is_ui_screen_visible || !g_dluma_set_element_visible) return;
    __try {
        if (h->level && h->level!=level) {
            h->level=0; h->screen=-1; h->visible=0; h->started=0;
        }
        if (!dluma_frontend_generation_active(h->generation) ||
            (h->closing && (now<h->closing || now-h->closing>=DLUMA_HINT_CLOSE_MS))) {
            h->text[0]=0;
            h->closing=0;
        }
        game=dluma_engine_game_frame_route_subobject(e);
        if (game) dluma_engine_game_frame_pause_state(game,&paused);
        mode=inventory ? 2 : (h->text[0] && !paused && !g_inventory_warning.visible ? 1 : 0);
        if (!mode) {
            stage="hide";
            if (h->visible && h->level==level && h->screen>=0 &&
                dluma_ui_find_screen(e,level,"DLUMA_NightHint.xui","DLUMA_NightHint")==h->screen)
                e->hide_ui_screen(level,h->screen);
            h->visible=0; h->started=0;
            return;
        }
        if (h->visible==mode && h->started && !h->closing &&
            now-h->started>=DLUMA_HINT_OPEN_MS && h->last_check>=h->started+DLUMA_HINT_OPEN_MS &&
            now-h->last_check<250U) return;
        stage="lookup";
        if (h->level && e->is_ui_screen_registered && !e->is_ui_screen_registered(level,h->screen))
            h->level=0;
        if (!h->level) {
            h->screen=dluma_ui_find_screen(e,level,"DLUMA_NightHint.xui","DLUMA_NightHint");
            if (h->screen<0) {
                stage="register";
                dluma_ttl_string_init(&name,"DLUMA_NightHint.xui");
                dluma_ttl_string_init(&skin,"");
                h->screen=e->register_ui_screen(level,&name,2,0,0,&skin,0xffffffffU);
            }
            if (h->screen<0) { h->text[0]=0; return; }
            h->level=level;
        }
        stage="load";
        root=e->find_ui_screen(level,h->screen);
        if (!root) root=e->load_ui_screen(level,h->screen);
        if (!root) return;
        stage="children";
        label=dluma_ui_find_required_child(root,"T_NightHint");
        group=dluma_ui_find_required_child(root,"G_NightHint");
        warning=dluma_ui_find_required_child(root,"G_IdleWarning");
        if (!group || !label || !warning) return;
        stage="show";
        if (!e->is_ui_screen_visible(level,h->screen))
            e->show_ui_screen(level,h->screen,0);
        dluma_ui_set_element_visible(group,mode==1);
        dluma_ui_set_element_visible(warning,mode==2);
        if (!h->started || h->visible!=mode) {
            if (mode==1) {
                stage="text";
                dluma_ui_set_text_element_long(label,h->text);
            }
            h->started=now;
            dluma_log_pair("INFO","night_hint",mode==1 ? "shown" : "inventory_warning");
        }
        if (mode==1) {
            const float reveal=dluma_hint_reveal(now-(h->closing ? h->closing : h->started),h->closing!=0);
            dluma_ui_hint_size(h,root,group,label,reveal);
        }
        h->visible=mode;
        h->last_check=now;
    } __except(1) {
        dluma_log_pair("WARN","night_hint",stage);
        h->text[0]=0;
        h->started=now;
    }
}

static void dluma_ui_night_hint_tick(void* level,ULONGLONG now)
{
    dluma_ui_notice_tick(&g_night_hint,level,now,0);
}
