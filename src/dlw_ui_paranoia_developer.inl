/* Player MenuDeveloperList hooks. The list and all row pointers are borrowed
 * only while the validated owner is visible. The Player's switch callback
 * casts stock row data to UIDataInt, so our null-data rows must be consumed
 * before forwarding to that callback. */
#define DLUMA_PARANOIA_DEV_VTABLE_RVA 0x016A5598UL
#define DLUMA_PARANOIA_DEV_SHOW_SLOT_RVA 0x016A5A68UL
#define DLUMA_PARANOIA_DEV_HIDE_SLOT_RVA 0x016A5A70UL
#define DLUMA_PARANOIA_DEV_SWITCH_SLOT_RVA 0x016A6440UL
#define DLUMA_PARANOIA_DEV_SHOW_RVA 0x007EC2E0UL
#define DLUMA_PARANOIA_DEV_HIDE_RVA 0x007EC340UL
#define DLUMA_PARANOIA_DEV_SWITCH_RVA 0x007EC520UL
#define DLUMA_PARANOIA_DEV_LIST_OFFSET 992U
#define DLUMA_PARANOIA_DEV_ROWS 10U

typedef void (__fastcall *DlumaParanoiaDeveloperSwitchFn)(void *screen);
typedef ULONG_PTR (__fastcall *DlumaParanoiaDeveloperShowFn)(void *screen, void *data);
typedef ULONG_PTR (__fastcall *DlumaParanoiaDeveloperHideFn)(void *screen, unsigned char immediate);
static DlumaParanoiaDeveloperShowFn g_dluma_paranoia_dev_show_original;
static DlumaParanoiaDeveloperHideFn g_dluma_paranoia_dev_hide_original;
static DlumaParanoiaDeveloperSwitchFn g_dluma_paranoia_dev_switch_original;
static void **g_dluma_paranoia_dev_show_slot;
static void **g_dluma_paranoia_dev_hide_slot;
static void **g_dluma_paranoia_dev_switch_slot;
static void *g_dluma_paranoia_dev_owner;
static void *g_dluma_paranoia_dev_list;
static void *g_dluma_paranoia_dev_rows[DLUMA_PARANOIA_DEV_ROWS];
static int g_dluma_paranoia_dev_first = -1;
static unsigned int g_dluma_paranoia_dev_count;
static unsigned int g_dluma_paranoia_dev_time_choice;

static void *dluma_ui_paranoia_developer_list(void *screen)
{
    void *list, *level;
    if (!screen || !g_dluma_registry_gamedll_base ||
        !dluma_is_readable(screen, DLUMA_PARANOIA_DEV_LIST_OFFSET + sizeof(void *)) ||
        *(void ***)screen != (void **)(g_dluma_registry_gamedll_base + DLUMA_PARANOIA_DEV_VTABLE_RVA) ||
        !g_dluma_get_object_level)
        return 0;
    list = *(void **)((BYTE *)screen + DLUMA_PARANOIA_DEV_LIST_OFFSET);
    if (!dluma_ui_workshop_validate_list(list)) return 0;
    level = g_dluma_get_object_level(screen);
    return level && g_dluma_get_object_level(list) == level ? list : 0;
}

static void dluma_ui_paranoia_developer_forget(void)
{
    g_dluma_paranoia_dev_owner = 0;
    g_dluma_paranoia_dev_list = 0;
    g_dluma_paranoia_dev_first = -1;
    g_dluma_paranoia_dev_count = 0;
    memset(g_dluma_paranoia_dev_rows, 0, sizeof(g_dluma_paranoia_dev_rows));
}

static int dluma_ui_paranoia_developer_owned(void *screen, void *list, unsigned int index)
{
    int slot = g_dluma_paranoia_dev_first + (int)index;
    return screen == g_dluma_paranoia_dev_owner && list == g_dluma_paranoia_dev_list &&
        index < g_dluma_paranoia_dev_count && slot >= 0 &&
        slot < dluma_ui_workshop_list_count(list) &&
        dluma_ui_workshop_list_item(list, (unsigned int)slot) == g_dluma_paranoia_dev_rows[index];
}

static void dluma_ui_paranoia_developer_label(unsigned int index)
{
    static const char *const labels[] = {
        "Paranoia - Respawn on catch", "Paranoia - Debug lines",
        "Paranoia - Forced encounter", "Paranoia - Spawn now",
        "Paranoia - Retire encounter", "Paranoia - Freeze pursuit",
        "Paranoia - Set time", "Paranoia - Timing overlay", "Paranoia Developer Mode",
        "Paranoia - Force hint"};
    static const char *const types[] = {"Auto", "Chaser", "Angel", "Watcher"};
    char text[160];
    int value;
    if (index >= g_dluma_paranoia_dev_count) return;
    dluma_str_copy(text, sizeof(text), labels[index]);
    if (index == 0 || index == 1 || index == 5 || index == 7 || index == 8) {
        dluma_str_append(text, sizeof(text), dluma_frontend_debug_setting(index) ? "  ON" : "  OFF");
    } else if (index == 9) {
        dluma_str_append(text,sizeof(text),dluma_frontend_debug_setting(9) ? "  Queued" : "  (night)");
    } else if (index == 2) {
        value = dluma_frontend_debug_setting(2);
        if (value < 0 || value > 3) value = 0;
        dluma_str_append(text, sizeof(text), "  ");
        dluma_str_append(text, sizeof(text), types[value]);
    } else if (index == 6) {
        static const char *const next_time[] = {"  next Evening", "  next Night", "  next Morning"};
        dluma_str_append(text, sizeof(text), next_time[g_dluma_paranoia_dev_time_choice % 3U]);
    }
    dluma_ui_set_element_text(g_dluma_paranoia_dev_rows[index], text);
}

/* Remove only rows that still occupy their original positions and have the
 * exact borrowed item identities. A mismatch leaves the list untouched. */
static void dluma_ui_paranoia_developer_remove(void *screen, void *list)
{
    unsigned int i;
    if (!g_dluma_paranoia_dev_count) { dluma_ui_paranoia_developer_forget(); return; }
    if (!g_dluma_list_remove_item || screen != g_dluma_paranoia_dev_owner ||
        list != g_dluma_paranoia_dev_list) return;
    for (i = 0; i < g_dluma_paranoia_dev_count; ++i)
        if (!dluma_ui_paranoia_developer_owned(screen, list, i)) return;
    for (i = g_dluma_paranoia_dev_count; i > 0; --i) {
        int before = dluma_ui_workshop_list_count(list);
        (void)g_dluma_list_remove_item(list, g_dluma_paranoia_dev_first + (int)i - 1, 1);
        if (dluma_ui_workshop_list_count(list) != before - 1) return;
        g_dluma_paranoia_dev_rows[i - 1U] = 0;
        --g_dluma_paranoia_dev_count;
    }
    dluma_ui_paranoia_developer_forget();
}

static void dluma_ui_paranoia_developer_add(void *screen)
{
    DlumaTtlString *row_template;
    void *list;
    unsigned int i;
    int first;
    if (!g_dluma.config.developer_mode || !dluma_frontend_run_active() ||
        dluma_dual_host_runtime_kind() != DLUMA_HOST_PLAYER_STANDALONE ||
        !g_dluma_list_add_item || !g_dluma_list_remove_item) return;
    list = dluma_ui_paranoia_developer_list(screen);
    if (!list) return;
    if (g_dluma_paranoia_dev_count) {
        if (screen == g_dluma_paranoia_dev_owner && list == g_dluma_paranoia_dev_list) {
            for (i = 0; i < g_dluma_paranoia_dev_count; ++i)
                if (!dluma_ui_paranoia_developer_owned(screen, list, i)) break;
            if (i == g_dluma_paranoia_dev_count) return;
            if (dluma_ui_workshop_list_count(list) > g_dluma_paranoia_dev_first) return;
        }
        /* Retired owners are comparison tokens only; never dereference them. */
        dluma_ui_paranoia_developer_forget();
    }
    first = dluma_ui_workshop_list_count(list);
    if (first < 0 || first > 1000 - (int)DLUMA_PARANOIA_DEV_ROWS) return;
    row_template = (DlumaTtlString *)(g_dluma_registry_gamedll_base + DLUMA_DEVTOOLS_DEFAULT_LIST_TEMPLATE_RVA);
    if (!dluma_is_readable(row_template, sizeof(*row_template))) return;
    g_dluma_paranoia_dev_owner = screen;
    g_dluma_paranoia_dev_list = list;
    g_dluma_paranoia_dev_first = first;
    for (i = 0; i < DLUMA_PARANOIA_DEV_ROWS; ++i) {
        WCHAR wide[160]; DlumaTtlWideString text;
        void *item;
        if (!dluma_ttl_wide_string_init_utf8(&text, wide, DLUMA_ARRAY_COUNT(wide), "Paranoia")) break;
        item = g_dluma_list_add_item(list, &text, 0, row_template, 1, -1);
        if (!item) break;
        g_dluma_paranoia_dev_rows[i] = item;
        ++g_dluma_paranoia_dev_count;
        if (!dluma_ui_paranoia_developer_owned(screen, list, i)) break;
        if (g_dluma_set_element_can_focus) g_dluma_set_element_can_focus(item, 1);
        dluma_ui_paranoia_developer_label(i);
    }
    if (g_dluma_paranoia_dev_count != DLUMA_PARANOIA_DEV_ROWS)
        dluma_ui_paranoia_developer_remove(screen, list);
}

static ULONG_PTR __fastcall dluma_ui_paranoia_developer_show(void *screen, void *data)
{
    ULONG_PTR result = 0;
    dluma_atomic_increment(&g_dluma_registry_active_calls);
    if (g_dluma_paranoia_dev_show_original) result = g_dluma_paranoia_dev_show_original(screen, data);
    if (!g_dluma_registry_hooks_stopping && !g_dluma_registry_runtime_disabled && !g_dluma.stop_requested)
        dluma_ui_paranoia_developer_add(screen);
    dluma_atomic_decrement(&g_dluma_registry_active_calls);
    return result;
}

static ULONG_PTR __fastcall dluma_ui_paranoia_developer_hide(void *screen, unsigned char immediate)
{
    void *list;
    ULONG_PTR result = 0;
    dluma_atomic_increment(&g_dluma_registry_active_calls);
    list = dluma_ui_paranoia_developer_list(screen);
    if (list) dluma_ui_paranoia_developer_remove(screen, list);
    if (g_dluma_paranoia_dev_hide_original) result = g_dluma_paranoia_dev_hide_original(screen, immediate);
    dluma_atomic_decrement(&g_dluma_registry_active_calls);
    return result;
}

static void __fastcall dluma_ui_paranoia_developer_switch(void *screen)
{
    void *list;
    int selected, index, value;
    int handled = 0;
    dluma_atomic_increment(&g_dluma_registry_active_calls);
    list = dluma_ui_paranoia_developer_list(screen);
    selected = list ? dluma_ui_list_get_selection(list) : -1;
    index = selected - g_dluma_paranoia_dev_first;
    if (selected >= 0 && index >= 0 && (unsigned int)index < g_dluma_paranoia_dev_count &&
        dluma_ui_paranoia_developer_owned(screen, list, (unsigned int)index)) {
        handled = 1;
        if (!g_dluma_registry_hooks_stopping && !g_dluma_registry_runtime_disabled &&
            !g_dluma.stop_requested && g_dluma.config.developer_mode && dluma_frontend_run_active()) {
            if (index == 3 || index == 4 || index == 9) value = 1;
            else if (index == 2) {
                value = dluma_frontend_debug_setting(2);
                if (value < 0 || value > 3) value = 0;
                value = (value + 1) % 4;
            }
            else if (index == 6) value = (int)(g_dluma_paranoia_dev_time_choice = g_dluma_paranoia_dev_time_choice % 3U + 1U);
            else value = !dluma_frontend_debug_setting((unsigned int)index);
            dluma_frontend_set_debug_setting((unsigned int)index, value);
            dluma_ui_paranoia_developer_label((unsigned int)index);
        }
    }
    if (!handled && g_dluma_paranoia_dev_switch_original)
        g_dluma_paranoia_dev_switch_original(screen);
    dluma_atomic_decrement(&g_dluma_registry_active_calls);
}
