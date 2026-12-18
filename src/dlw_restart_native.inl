/* Exact CBC7 Player modal adapter. Borrow receivers only on the serialized UI
 * thread. Persistent owner/dialog values are comparison tokens, not references. */
typedef ULONG_PTR (__fastcall *DlumaRestartResponseFn)(void *, unsigned int);
typedef void *(__cdecl *DlumaRestartCastFn)(void *, long, void *, void *, int);
typedef ULONG_PTR (__fastcall *DlumaRestartModalFn)(void *, unsigned int, unsigned int,
    const DlumaTtlString *, const DlumaTtlString *, const DlumaTtlString *,
    const DlumaTtlString *, const DlumaTtlString *);
static DlumaRestartDialog g_dluma_restart_dialog;
static DlumaRestartDelivery g_dluma_restart_delivery;
static DlumaPauseWarning g_dluma_pause_warning;
static volatile LONG g_dluma_pause_warning_operation;
static volatile LONG g_dluma_pause_warning_dismissed;
static uintptr_t g_dluma_pause_warning_level;
static uintptr_t g_dluma_pause_warning_owner;
static int g_dluma_pause_warning_screen_id = -1;
static unsigned int g_dluma_pause_warning_generation;
static unsigned char g_dluma_pause_warning_close_pending;
#include "dlw_restart_admission.h"
static volatile LONG g_dluma_restart_admission;
static DlumaRestartResponseFn g_dluma_restart_response_original[4][2];
static void **g_dluma_restart_response_slots[4][2];
static const DWORD g_dluma_restart_tables[4] = {0x016F5388UL,0x016B8CB8UL,0x016C6428UL,0x019D1788UL};
static const DWORD g_dluma_restart_results[4][2] = {
    {0x0091DAF0UL,0x011DE510UL},{0x0082BFA0UL,0x0082C1D0UL},
    {0x0085F6A0UL,0x0085F8E0UL},{0x01240B20UL,0x011DE510UL}};
static unsigned int g_dluma_restart_operations_issued;

static const char *g_dluma_restart_binding_reason="not_checked";
static int dluma_ui_restart_diagnostic(const char *reason)
{
    static const char *seen[32];static unsigned emitted;unsigned i;
    if(!g_dluma_restart_exit.queued){emitted=0;return 0;}
    for(i=0;i<emitted;++i)if(seen[i]==reason)return 0;
    if(emitted>=32)return 0;seen[emitted++]=reason;
    dluma_log_pair("INFO","restart_notice_wait",reason);return 1;
}
static int dluma_ui_restart_binding_fail(const char *reason)
{g_dluma_restart_binding_reason=reason;return 0;}
static int dluma_ui_restart_binding(void *owner, void **dialog_out, int linked)
{
    BYTE *base=g_dluma_registry_gamedll_base;
    void **table;
    void *level,*module,*dialog;
    DlumaRestartCastFn cast;
    unsigned int i;
    if(!base || !owner || !g_dluma_get_object_level ||
       !dluma_is_readable(owner,0xB0))return dluma_ui_restart_binding_fail("owner_unreadable_or_api_missing");
    table=*(void ***)owner;
    for(i=0;i<4;++i)if(table==(void **)(base+g_dluma_restart_tables[i]))break;
    if(i==4 || table[0x908/8]!=(void *)(base+0x011F8EE0UL) ||
       table[0x930/8]!=(void *)(base+0x011F9300UL))return dluma_ui_restart_binding_fail("owner_vtable_or_modal_slots");
    level=g_dluma_get_object_level(owner);
    if(!level)return dluma_ui_restart_binding_fail("object_level_missing");
    cast=(DlumaRestartCastFn)*(void **)(base+0x013CC1E8UL);
    if(!cast)return dluma_ui_restart_binding_fail("cast_missing");
    module=cast(level,0,base+0x01CBB4C0UL,base+0x01CCD2A0UL,0);
    if(!module || !dluma_is_readable(module,0x9F0))return dluma_ui_restart_binding_fail("menu_module_missing");
    dialog=*(void **)((BYTE *)module+0x9E8);
    if(!dialog || !dluma_is_readable(dialog,0x158))return dluma_ui_restart_binding_fail("dialog_missing");
    table=*(void ***)dialog;
    /* Player can instantiate MenuYesNoDialogDw for this registration.
     * Both stock controllers share the configure, result and Hide paths. */
    if((table!=(void **)(base+0x0197BA78UL) &&
        table!=(void **)(base+0x017007A8UL)) ||
       table[0x4D8/8]!=(void *)(base+0x011E3840UL) ||
       table[0xAA0/8]!=(void *)(base+0x011E2DC0UL) ||
       table[0xAA8/8]!=(void *)(base+0x011E2F00UL) ||
       table[0xAC0/8]!=(void *)(base+0x011E3C20UL))
        return dluma_ui_restart_binding_fail("dialog_vtable_or_slots");
    if(linked) {
        if(*(void **)((BYTE *)owner+0xA0)!=dialog ||
           *(void **)((BYTE *)dialog+0x150)!=owner)return dluma_ui_restart_binding_fail("linked_owner_mismatch");
    } else if(*(void **)((BYTE *)owner+0xA0) ||
              *(void **)((BYTE *)dialog+0x150))return dluma_ui_restart_binding_fail("existing_modal_links");
    *dialog_out=dialog;return 1;
}

/* Only the owned warning colors the shared question. Restore the stock
 * MenuYesNoDialog body before Hide hands the dialog to the next user. */
static void dluma_ui_pause_question(void* dialog,int warning)
{
    DlumaUiVec3 color={0.557f,0.557f,0.557f};
    void *body=dluma_ui_find_required_child(dialog,"TextQuestion");
    if (!body) return;
    if (warning) {
        color.x=1.0f; color.y=color.z=0.16f;
        dluma_ui_set_text_element_long(body,"STOP HIDING");
    }
    if (g_dluma_set_text_element_color) g_dluma_set_text_element_color(body,&color);
}

static ULONG_PTR dluma_ui_restart_response(void *owner,unsigned int operation,
    unsigned int kind,unsigned int negative)
{
    DlumaRestartResponseFn original=g_dluma_restart_response_original[kind][negative];
    ULONG_PTR result=0;
    void *dialog=0;
    dluma_atomic_increment(&g_dluma_registry_active_calls);
    if(dluma_ui_restart_binding(owner,&dialog,1) &&
       *(unsigned int *)((BYTE *)dialog+0x108)==operation &&
       dluma_restart_dialog_matches(&g_dluma_restart_dialog,(uintptr_t)owner,
          (uintptr_t)dialog,g_dluma.active_project_owner_transition_generation,operation)) {
        unsigned int revision=g_dluma_restart_dialog.revision;
        int pause_warning = operation == (unsigned int)dluma_atomic_compare_exchange(
            &g_dluma_pause_warning_operation, 0, 0);
        DlumaMenuHideFn cleanup=(DlumaMenuHideFn)(*(void ***)owner)[0x930/8];
        /* Clear first: stock Hide invokes callbacks and can re-enter. Both OK
         * and Escape dismiss this informational notice, never restart the game. */
        if (pause_warning) dluma_ui_pause_question(dialog,0);
        dluma_restart_dialog_cancel(&g_dluma_restart_dialog);
        cleanup(owner,0);
        dluma_atomic_decrement((volatile LONG *)&g_dluma_restart_delivery.pending);
        if (pause_warning)
            dluma_atomic_exchange(&g_dluma_pause_warning_dismissed, 1);
        else if (revision != 0xFFFFFFFFU)
            (void)dluma_restart_acknowledge_revision(&g_dluma_ui_restart_state,revision);
        dluma_log_pair("INFO",pause_warning ? "pause_warning_result" : "restart_notice_result",
            negative ? "dismissed" : "acknowledged");
    } else if(dluma_restart_operation_issued(g_dluma_restart_operations_issued,operation)) {
        /* Issued IDs remain ours after dismissal, owner invalidation, and map
         * changes. A stale delivery must neither touch a new dialog nor enter
         * the Workshop/Pause gameplay-changing response override. */
        dluma_log_pair("INFO","restart_notice_result","stale_owned_result_ignored");
    } else if(operation==0xFFFFFFFFU && g_dluma_restart_dialog.active &&
              g_dluma_restart_dialog.owner==(uintptr_t)owner) {
        dluma_restart_dialog_cancel(&g_dluma_restart_dialog);
        dluma_log_pair("INFO","restart_notice_result","owned_request_invalidated");
    } else if(original)result=original(owner,operation);
    dluma_atomic_decrement(&g_dluma_registry_active_calls);
    return result;
}
#define DLUMA_RESTART_WRAPPER(name,kind,negative) \
static ULONG_PTR __fastcall name(void *owner,unsigned int operation) \
{ return dluma_ui_restart_response(owner,operation,kind,negative); }
static int dluma_ui_workshop_restart_response(void *screen, unsigned int operation)
{
    if (!dluma_restart_operation_issued(g_dluma_restart_operations_issued,operation) &&
        !(operation==0xFFFFFFFFU && g_dluma_restart_dialog.active &&
          g_dluma_restart_dialog.owner==(uintptr_t)screen)) return 0;
    (void)dluma_ui_restart_response(screen,operation,0,0);
    return 1;
}
DLUMA_RESTART_WRAPPER(dluma_ui_restart_workshop_no,0,1)
DLUMA_RESTART_WRAPPER(dluma_ui_restart_pause_yes,1,0)
DLUMA_RESTART_WRAPPER(dluma_ui_restart_pause_no,1,1)
DLUMA_RESTART_WRAPPER(dluma_ui_restart_main_yes,2,0)
DLUMA_RESTART_WRAPPER(dluma_ui_restart_main_no,2,1)
DLUMA_RESTART_WRAPPER(dluma_ui_restart_options_yes,3,0)
DLUMA_RESTART_WRAPPER(dluma_ui_restart_options_no,3,1)
#undef DLUMA_RESTART_WRAPPER
static void *g_dluma_restart_response_hooks[4][2]={
 {0,(void *)dluma_ui_restart_workshop_no},
 {(void *)dluma_ui_restart_pause_yes,(void *)dluma_ui_restart_pause_no},
 {(void *)dluma_ui_restart_main_yes,(void *)dluma_ui_restart_main_no},
 {(void *)dluma_ui_restart_options_yes,(void *)dluma_ui_restart_options_no}};

static int dluma_ui_restart_find(void *level,const char *path)
{
    char full[160],stem[128];
    const char *names[]={full,path,stem};
    unsigned int n,i;
    DlumaGetUIScreenIdFn lookup=dluma_ui_get_screen_lookup(&g_dluma.engine);
    if(!level || !lookup)return -1;
    dluma_str_copy(full,sizeof(full),"data\\menu\\scr\\");
    dluma_str_append(full,sizeof(full),path);
    dluma_str_copy(stem,sizeof(stem),path);
    n=(unsigned int)strlen(stem);
    if(n>4 && !strcmp(stem+n-4,".xui"))stem[n-4]=0;
    /* A registered but hidden screen must not shadow a visible alias. */
    for(i=0;i<DLUMA_ARRAY_COUNT(names);++i){
        DlumaTtlString key;
        dluma_ttl_string_init(&key,names[i]);
        int id=lookup(level,&key);
        if(id>=0 && g_dluma.engine.is_ui_screen_visible(level,id))return id;
    }
    if(!strcmp(path,"MenuMain.xui")){
        int id=dluma_ui_find_main_menu_screen(&g_dluma.engine,level);
        if(id>=0 && g_dluma.engine.is_ui_screen_visible(level,id))return id;
    }
    return -1;
}
static int dluma_ui_restart_script_visible(void *level,const char *path)
{
    return dluma_ui_restart_find(level,path)>=0;
}
static void dluma_ui_restart_tick_body(void *level)
{
    static const char *const nested[]={"MenuDLUMAMods.xui","MenuDLUMALoaderSettings.xui",
      "MenuDLUMAModConfig.xui","MenuDLUMAModDetails.xui","MenuDLUMAValueEditor.xui","MenuDLUMALogs.xui"};
    static const char *const destinations[]={"MenuInGame.xui","MenuOptionsInGame.xui",
      "MenuOptions.xui","MenuMain.xui"};
    const DlumaRestartReturn *destination=&g_dluma_restart_exit.destination;
    unsigned int i;int visible_destination=0;
    if(g_dluma_restart_dialog.active && g_dluma_restart_dialog.generation!=
       g_dluma.active_project_owner_transition_generation)
        dluma_restart_dialog_cancel(&g_dluma_restart_dialog);
    if(!level){dluma_ui_restart_diagnostic("level_missing");return;}
    if(!g_dluma_registry_hooks_installed||g_dluma_registry_hooks_stopping||g_dluma_registry_runtime_disabled){dluma_ui_restart_diagnostic("registry_unavailable");return;}
    if(g_dluma_restart_dialog.active){dluma_ui_restart_diagnostic("dialog_active");return;}
    if(!g_dluma.engine.is_ui_screen_visible||!g_dluma.engine.find_ui_screen||!g_dluma.engine.get_owner_screen){dluma_ui_restart_diagnostic("screen_api_missing");return;}
    if(!dluma_restart_exit_ready(&g_dluma_restart_exit,g_dluma.active_project_owner_transition_generation,g_dluma_restart_frame,dluma_ui_restart_notice_pending(),1,0)){dluma_ui_restart_diagnostic("exit_not_ready");return;}
    /* A custom map's gameplay level and its menu level are distinct. Use the
     * checked frontend sample from the same native Hide and owner generation.
     * Expire the exit before opening a modal after a later menu visit. */
    if(GetTickCount64()-g_dluma_restart_exit.queued_ms>2500) {
        dluma_ui_restart_diagnostic("menu_return_expired");
        g_dluma_restart_exit.queued=0;
        return;
    }
    if(destination->level_token && destination->level_token!=(uintptr_t)level) {
        void *menu_level=dluma_ui_discord_copy_live_frontend_level();
        if((uintptr_t)menu_level!=destination->level_token) {
            dluma_ui_restart_diagnostic("return_level_mismatch");
            return;
        }
        level=menu_level;
        dluma_ui_restart_diagnostic("using_menu_level");
    }
    for(i=0;i<DLUMA_ARRAY_COUNT(nested);++i)
        if(dluma_ui_restart_script_visible(level,nested[i])){if(dluma_ui_restart_diagnostic("nested_screen_visible"))dluma_log_pair("INFO","restart_notice_nested",nested[i]);return;}
    for(i=0;i<(destination->owner_token?1:DLUMA_ARRAY_COUNT(destinations));++i) {
        unsigned int operation;
        int id;
        const char *label=destinations[i];
        void *root,*owner,*dialog=0;
        DlumaTtlString title,question,ok,empty;
        DlumaRestartModalFn show;
        if(destination->owner_token) {
            label="MenuOptions return";
            id=destination->owner_screen_id;
            if(g_dluma.engine.is_ui_screen_visible(level,destination->settings_screen_id) ||
               !g_dluma.engine.is_ui_screen_visible(level,id)) {
                dluma_ui_restart_diagnostic("options_return_not_visible");
                return;
            }
        } else {
            id=dluma_ui_restart_find(level,label);
        }
        if(id<0)continue;
        visible_destination=1;
        root=g_dluma.engine.find_ui_screen(level,id);
        if(!root){dluma_ui_restart_diagnostic("destination_root_missing");continue;}
        owner=g_dluma.engine.get_owner_screen(root);
        if(!owner)owner=root;
        if(destination->owner_token &&
           ((uintptr_t)owner!=destination->owner_token || !g_dluma.engine.get_screen_id ||
            g_dluma.engine.get_screen_id(owner)!=id)) {
            dluma_ui_restart_diagnostic("options_return_owner_mismatch");
            return;
        }
        if(!dluma_ui_restart_binding(owner,&dialog,0)){if(dluma_ui_restart_diagnostic(g_dluma_restart_binding_reason))dluma_log_pair("INFO","restart_notice_destination",label);continue;}
        operation=dluma_restart_operation_issue(&g_dluma_restart_operations_issued);
        if(!operation)return;
        if(!dluma_restart_dialog_begin(&g_dluma_restart_dialog,(uintptr_t)owner,
          (uintptr_t)dialog,g_dluma.active_project_owner_transition_generation,
          operation,g_dluma_ui_restart_state.revision))return;
        dluma_ttl_string_init(&title,"Restart required");
        dluma_ttl_string_init(&question,"Some changes will take effect after you restart the game.");
        dluma_ttl_string_init(&ok,"OK");
        dluma_ttl_string_init(&empty,"");
        show=(DlumaRestartModalFn)(*(void ***)owner)[0x908/8];
        /* One presentation attempt per exit; a failed bind must not call
         * native Show every frame. Pending edits remain for the next exit. */
        g_dluma_restart_exit.queued=0;
        dluma_atomic_increment((volatile LONG *)&g_dluma_restart_delivery.pending);
        show(owner,operation,0,&title,&question,&ok,&empty,&empty);
        /* A synchronous response can retire this delivery before Show returns.
         * Invalidation can also leave its delivery outstanding. In either case
         * this presenter no longer owns the latch or its retirement decision. */
        if(!g_dluma_restart_dialog.active ||
           g_dluma_restart_dialog.operation!=operation)return;
        if(dluma_ui_restart_binding(owner,&dialog,1) &&
           *(unsigned int *)((BYTE *)dialog+0x108)==operation) {
            g_dluma_restart_exit.queued=0;
            dluma_log_pair("INFO","restart_notice","native_dialog_presented");
        } else {
            /* If both links are still empty, no native request survived.
             * Otherwise retain the debt even though this latch is unusable. */
            if(dluma_ui_restart_binding(owner,&dialog,0))
                dluma_atomic_decrement((volatile LONG *)&g_dluma_restart_delivery.pending);
            dluma_restart_dialog_cancel(&g_dluma_restart_dialog);
            dluma_log_pair("WARN","restart_notice","native_dialog_not_bound");
        }
        return;
    }
    if(!visible_destination)dluma_ui_restart_diagnostic("no_visible_destination");
}

/* Admission remains held through the full presenter, including post-Show
 * bookkeeping and synchronous result delivery. Closure never waits in a callback. */
static void dluma_ui_restart_tick(void *level)
{
    if(!dluma_restart_admission_enter(&g_dluma_restart_admission)){dluma_ui_restart_diagnostic("admission_closed");return;}
    __try {dluma_ui_restart_tick_body(level);}
    __finally {dluma_restart_admission_leave(&g_dluma_restart_admission);}
}
