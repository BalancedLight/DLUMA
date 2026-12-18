/* Native Player pause warning. Stored addresses are comparison tokens only;
 * every use resolves the current screen and dialog again on the game thread. */
static void *dluma_ui_pause_warning_owner(void *level, int screen_id)
{
    void *root, *owner;
    if (!level || screen_id < 0 || !g_dluma.engine.find_ui_screen ||
        !g_dluma.engine.get_owner_screen || !g_dluma.engine.get_screen_id ||
        !g_dluma_get_object_level || !g_dluma_registry_gamedll_base)
        return 0;
    root = g_dluma.engine.find_ui_screen(level, screen_id);
    if (!root) return 0;
    owner = g_dluma.engine.get_owner_screen(root);
    if (!owner) owner = root;
    if (!dluma_is_readable(owner, 0x3D8U) ||
        *(void ***)owner != (void **)(g_dluma_registry_gamedll_base + 0x016B8CB8UL) ||
        g_dluma.engine.get_screen_id(owner) != screen_id ||
        g_dluma_get_object_level(owner) != level)
        return 0;
    return owner;
}

static void *dluma_ui_pause_warning_level(void *current_level)
{
    void *frontend;
    if ((uintptr_t)current_level == g_dluma_pause_warning_level)
        return current_level;
    frontend = dluma_ui_discord_copy_live_frontend_level();
    return (uintptr_t)frontend == g_dluma_pause_warning_level ? frontend : 0;
}

static void dluma_ui_pause_warning_forget(void)
{
    dluma_atomic_exchange(&g_dluma_pause_warning_operation, 0);
    dluma_atomic_exchange(&g_dluma_pause_warning_dismissed, 0);
    g_dluma_pause_warning_level = 0;
    g_dluma_pause_warning_owner = 0;
    g_dluma_pause_warning_screen_id = -1;
    g_dluma_pause_warning_generation = 0;
}

static int dluma_ui_pause_warning_close(void *current_level)
{
    void *level = dluma_ui_pause_warning_level(current_level);
    void *owner, *dialog = 0;
    unsigned int operation = (unsigned int)dluma_atomic_compare_exchange(
        &g_dluma_pause_warning_operation, 0, 0);
    DlumaMenuHideFn cleanup;
    if (!operation) return 1;
    if (dluma_atomic_compare_exchange(&g_dluma_pause_warning_dismissed, 0, 0)) {
        dluma_atomic_exchange(&g_dluma_pause_warning_operation, 0);
        return 1;
    }
    if (!level || !(owner = dluma_ui_pause_warning_owner(
            level, g_dluma_pause_warning_screen_id)) ||
        (uintptr_t)owner != g_dluma_pause_warning_owner)
        return 0;
    if (g_dluma_restart_dialog.active && g_dluma_restart_dialog.operation==operation &&
        dluma_ui_restart_binding(owner,&dialog,0)) {
        /* Player can unlink the dialog before dispatching a response. */
        dluma_ui_pause_question(dialog,0);
        dluma_restart_dialog_cancel(&g_dluma_restart_dialog);
    }
    if (!g_dluma_restart_dialog.active) {
        /* The stock screen can dispose an invalidated dialog without a
         * result. Retire only after the original owner has no modal links. */
        if (!dluma_ui_restart_binding(owner, &dialog, 0)) return 0;
        dluma_atomic_decrement((volatile LONG *)&g_dluma_restart_delivery.pending);
        dluma_atomic_exchange(&g_dluma_pause_warning_operation, 0);
        return 1;
    }
    if (g_dluma_restart_dialog.operation != operation) return 0;
    if (!dluma_ui_restart_binding(owner, &dialog, 1) ||
        !dluma_restart_dialog_matches(&g_dluma_restart_dialog,
            (uintptr_t)owner, (uintptr_t)dialog,
            g_dluma_restart_dialog.generation, operation) ||
        *(unsigned int *)((BYTE *)dialog + 0x108U) != operation)
        return 0;
    cleanup = (DlumaMenuHideFn)(*(void ***)owner)[0x930U / 8U];
    dluma_restart_dialog_cancel(&g_dluma_restart_dialog);
    dluma_ui_pause_question(dialog,0);
    cleanup(owner, 0);
    dluma_atomic_decrement((volatile LONG *)&g_dluma_restart_delivery.pending);
    dluma_atomic_exchange(&g_dluma_pause_warning_operation, 0);
    return 1;
}

static int dluma_ui_pause_warning_show(
    void *level, void *owner, int screen_id, unsigned int generation,
    ULONGLONG now)
{
    void *dialog = 0;
    unsigned int operation;
    DlumaTtlString question, empty, ok;
    DlumaRestartModalFn show;
    if (!level || !owner || g_dluma_restart_dialog.active ||
        !g_dluma_restart_response_original[1][0] ||
        !g_dluma_restart_response_original[1][1] ||
        !dluma_ui_restart_binding(owner, &dialog, 0))
        return 0;
    operation = dluma_restart_operation_issue(&g_dluma_restart_operations_issued);
    if (!operation || !dluma_restart_dialog_begin(&g_dluma_restart_dialog,
            (uintptr_t)owner, (uintptr_t)dialog,
            g_dluma.active_project_owner_transition_generation,
            operation, 0xFFFFFFFFU))
        return 0;
    g_dluma_pause_warning_level = (uintptr_t)level;
    g_dluma_pause_warning_owner = (uintptr_t)owner;
    g_dluma_pause_warning_screen_id = screen_id;
    g_dluma_pause_warning_generation = generation;
    dluma_atomic_exchange(&g_dluma_pause_warning_dismissed, 0);
    dluma_atomic_exchange(&g_dluma_pause_warning_operation, (LONG)operation);
    dluma_ttl_string_init(&question, "STOP HIDING");
    dluma_ttl_string_init(&ok, "OK");
    dluma_ttl_string_init(&empty, "");
    show = (DlumaRestartModalFn)(*(void ***)owner)[0x908U / 8U];
    dluma_atomic_increment((volatile LONG *)&g_dluma_restart_delivery.pending);
    show(owner, operation, 0, &empty, &question, &ok, &empty, &empty);
    if (dluma_atomic_compare_exchange(&g_dluma_pause_warning_dismissed, 0, 0)) {
        dluma_pause_warning_shown(&g_dluma_pause_warning, now);
        return 1;
    }
    if (g_dluma_restart_dialog.active &&
        g_dluma_restart_dialog.operation == operation &&
        dluma_ui_restart_binding(owner, &dialog, 1) &&
        *(unsigned int *)((BYTE *)dialog + 0x108U) == operation) {
        dluma_pause_warning_shown(&g_dluma_pause_warning, now);
        dluma_ui_pause_question(dialog,1);
        dluma_log_pair("INFO", "pause_warning", "shown");
        return 1;
    }
    if (dluma_ui_restart_binding(owner, &dialog, 0)) {
        dluma_atomic_decrement((volatile LONG *)&g_dluma_restart_delivery.pending);
        dluma_restart_dialog_cancel(&g_dluma_restart_dialog);
        dluma_ui_pause_warning_forget();
    } else
        g_dluma_pause_warning_close_pending = 1U;
    return 0;
}

/* Standalone Player's MenuInGameDI and inventory screens share the same
 * GameDI request. It checks CanClose for both current screens and performs
 * the normal history, focus and pause transition. The call has no success
 * result. Observe the game state again on the next serialized UI update. */
typedef unsigned int (__fastcall *DlumaWarningStateFn)(void*);
typedef void (__fastcall *DlumaWarningCloseFn)(void*,unsigned int,void*);
typedef void* (__fastcall *DlumaWarningCurrentScreenFn)(void*);

static void* dluma_ui_warning_game(void)
{
    BYTE* base=g_dluma_registry_gamedll_base;
    void* game;
    void** table;
    int paused;
    if (!base || base!=(BYTE*)g_dluma.engine.game_frame_module ||
        !dluma_engine_game_frame_pause_state(
            dluma_engine_game_frame_route_subobject(&g_dluma.engine),&paused) ||
        !dluma_is_readable(base+DLUMA_DEVTOOLS_GAMEDI_GLOBAL_RVA,sizeof(void*))) return 0;
    game=*(void**)(base+DLUMA_DEVTOOLS_GAMEDI_GLOBAL_RVA);
    if (!game || !dluma_is_readable(game,sizeof(void*))) return 0;
    table=*(void***)game;
    if (table!=(void**)(base+DLUMA_DEVTOOLS_GAMEDI_PRIMARY_VTABLE_RVA) ||
        !dluma_is_readable(table,3032U+sizeof(void*)) ||
        table[2984/8]!=base+0x3DFB60U || table[2080/8]!=base+0x3CF5C0U ||
        table[2088/8]!=base+0x3CF7E0U || table[3032/8]!=base+0x3CF8F0U) return 0;
    return game;
}

static int dluma_ui_warning_in_menu(void* game)
{
    return game && ((DlumaWarningStateFn)(*(void***)game)[2984/8])(game)==8U;
}

static void* dluma_ui_warning_module(void)
{
    BYTE* base=g_dluma_registry_gamedll_base;
    void *module;
    void **table;
    if (!base || !dluma_is_readable(base+0x1D08160U,sizeof(void*))) return 0;
    module=*(void**)(base+0x1D08160U);
    if (!module || !dluma_is_readable(module,sizeof(void*))) return 0;
    table=*(void***)module;
    if (table!=(void**)(base+0x1678C38U) || !dluma_is_readable(table,2096U+sizeof(void*)) ||
        table[1872/8]!=base+0x11BDC60U || table[2088/8]!=base+0x11B65F0U) return 0;
    return module;
}

static int dluma_ui_warning_inventory(void* module,void* level)
{
    static const char* const pages[]={
        "MenuInventory.xui","MenuQuestLog.xui","MenuMap.xui","MenuSkills.xui",
        "MenuCraftItem.xui","MenuBlueprintDevelopment.xui","MenuCollectables.xui",
        "MenuCrafting.xui","MenuBTZSkills.xui"
    };
    unsigned int i;
    if (module) {
        void* screen=((DlumaWarningCurrentScreenFn)(*(void***)module)[1872/8])(module);
        if (screen && dluma_is_readable(screen,sizeof(void*))) {
            int id=g_dluma.engine.get_screen_id(screen);
            if (id>=0 && g_dluma.engine.is_ui_screen_visible(module,id)) {
                for (i=0;i<DLUMA_ARRAY_COUNT(pages);++i) {
                    char name[64];
                    dluma_str_copy(name,sizeof(name),pages[i]);
                    name[strlen(name)-4]=0;
                    if (dluma_ui_object_id_equals(screen,name) ||
                        dluma_ui_restart_find(module,pages[i])==id) return 1;
                }
                return 0;
            }
        }
    }
    return (module && dluma_ui_discord_any_script_visible(module,pages,DLUMA_ARRAY_COUNT(pages))) ||
        (level && level!=module && dluma_ui_discord_any_script_visible(level,pages,DLUMA_ARRAY_COUNT(pages)));
}

__declspec(dllimport) BOOL WINAPI GetKeyboardState(BYTE*);

static HWND dluma_ui_warning_window(void)
{
    HWND w=dluma_engine_get_window(&g_dluma.engine);
    DWORD pid=0;
    return w && w==GetForegroundWindow() && GetWindowThreadProcessId(w,&pid) &&
        pid==GetCurrentProcessId() ? w : 0;
}

/* No input history. Only check for current keyboard activity while the
 * selected inventory is open and Player owns the foreground window. */
static int dluma_ui_inventory_activity(void)
{
    BYTE state[256];
    unsigned int key;
    if (!dluma_ui_warning_window() || !GetKeyboardState(state)) return 0;
    for (key=8;key<255;++key) {
        if (key>=0xC3 && key<=0xDA) continue; /* gamepad virtual keys */
        if ((state[key]&0x80) && GetAsyncKeyState((int)key)<0) return 1;
    }
    return 0;
}

static unsigned int dluma_ui_warning_keys(void)
{
    if (!dluma_ui_warning_window()) return 0;
    return (GetAsyncKeyState(13)<0 ? 1U : 0U) | (GetAsyncKeyState(27)<0 ? 2U : 0U);
}

static void dluma_ui_pause_warning_tick(void *level, ULONGLONG now)
{
    static DlumaResumeRequest request;
    static ULONGLONG next_lookup;
    unsigned generation=dluma_frontend_quit_locked() ? dluma_lua_runtime_current_map_generation() : 0;
    int exempt=dluma_frontend_developer_mode();
    if (!generation && !g_inventory_warning.generation && !g_idle_layer.visible && !g_dluma_pause_warning.generation &&
        !request.generation && !g_dluma_pause_warning_close_pending) return;
    if (dluma_dual_host_runtime_kind()!=DLUMA_HOST_PLAYER_STANDALONE ||
        !dluma_engine_game_frame_dispatch_active_on_current_thread(&g_dluma.engine) ||
        !g_dluma.engine.is_ui_screen_visible || !g_dluma.engine.find_ui_screen ||
        !g_dluma.engine.get_owner_screen || !g_dluma.engine.get_screen_id) return;
    __try {
        void* game=dluma_ui_warning_game();
        int menu=dluma_ui_warning_in_menu(game);
        void* module=menu ? dluma_ui_warning_module() : 0;
        void* menu_level=module ? module : level;
        void* owner=0;
        int id=-1,inventory=0,dismissed=0;
        DlumaPauseAction action,inv;
        unsigned keys=0;
        if (!game) return;
        if (menu && generation && !exempt && menu_level) {
            if (!request.generation && !g_inventory_warning.generation &&
                !g_dluma_pause_warning.generation && now<next_lookup) return;
            next_lookup=now+125U;
            id=dluma_ui_restart_find(menu_level,"MenuInGame.xui");
            if (id<0 && level && menu_level!=level) {
                id=dluma_ui_restart_find(level,"MenuInGame.xui");
                if (id>=0) menu_level=level;
            }
            if (id<0) {
                void* alternate=dluma_ui_discord_copy_live_frontend_level();
                if (alternate && alternate!=level && alternate!=module) {
                    id=dluma_ui_restart_find(alternate,"MenuInGame.xui");
                    if (id>=0) menu_level=alternate;
                }
            }
            if (id>=0) owner=dluma_ui_pause_warning_owner(menu_level,id);
            if (!owner && !g_dluma_pause_warning.visible)
                inventory=dluma_ui_warning_inventory(module,level);
        }
        if (g_inventory_warning.visible || g_dluma_pause_warning.visible || request.generation)
            keys=dluma_ui_warning_keys();
        dismissed=keys || dluma_atomic_compare_exchange(&g_dluma_pause_warning_dismissed,0,0);
        inv=dluma_inventory_warning_step(&g_inventory_warning,now,generation,inventory,exempt,
            inventory && !g_inventory_warning.visible && dluma_ui_inventory_activity(),keys!=0);
        if (inv==DLUMA_PAUSE_SHOW) {
            dluma_pause_warning_shown(&g_inventory_warning,now);
            dluma_log_pair("INFO","inventory_warning","shown");
        }
        action=dluma_pause_warning_step(&g_dluma_pause_warning,now,generation,
            owner || (menu && g_dluma_pause_warning.visible &&
            (dismissed || g_dluma_restart_dialog.active)),exempt,dismissed);
        if (action==DLUMA_PAUSE_SHOW && owner)
            (void)dluma_ui_pause_warning_show(menu_level,owner,id,generation,now);
        if (g_inventory_warning.visible || g_idle_layer.visible) {
            void* overlay=module ? module : dluma_ui_warning_module();
            if (!overlay) overlay=level;
            if (overlay) dluma_ui_notice_tick(&g_idle_layer,overlay,now,g_inventory_warning.visible);
        }
        if (action==DLUMA_PAUSE_CANCEL || action==DLUMA_PAUSE_RESUME)
            g_dluma_pause_warning_close_pending=1;
        if (action==DLUMA_PAUSE_RESUME || inv==DLUMA_PAUSE_RESUME)
            dluma_resume_queue(&request,generation,now);
        if (g_dluma_pause_warning_close_pending) {
            if (dluma_ui_pause_warning_close(menu_level)) {
                g_dluma_pause_warning_close_pending=0;
                dluma_ui_pause_warning_forget();
            } else if (!menu || generation!=g_dluma_pause_warning_generation) {
                g_dluma_pause_warning_close_pending=0;
                dluma_ui_pause_warning_forget();
            }
        }
        if (request.generation) {
            int allowed=!keys && !exempt && !g_dluma_pause_warning_close_pending &&
                !g_dluma_restart_dialog.active && (owner || inventory) &&
                dluma_ui_warning_window() && dluma_ui_restart_find(menu_level,"MenuYesNoDialog.xui")<0;
            DlumaResumeResult step=dluma_resume_step(&request,now,generation,menu,allowed);
            if (step==DLUMA_RESUME_DISPATCH) {
                if (dluma_ui_warning_game()!=game || !dluma_ui_warning_in_menu(game)) return;
                ((DlumaWarningCloseFn)(*(void***)game)[2088/8])(game,0U,0);
                dluma_log_pair("INFO","pause_warning","native_close_requested");
            } else if (step==DLUMA_RESUME_LEFT)
                dluma_log_pair("INFO","pause_warning","left_menu");
            else if (step==DLUMA_RESUME_EXPIRED) {
                dluma_log_pair("WARN","pause_warning","still_in_menu");
                if (inventory) memset(&g_inventory_warning,0,sizeof(g_inventory_warning));
                if (owner) memset(&g_dluma_pause_warning,0,sizeof(g_dluma_pause_warning));
            }
        }
    } __except (1) {
        request.generation=0;
        dluma_log_pair("WARN","pause_warning","screen_unavailable");
    }
}
