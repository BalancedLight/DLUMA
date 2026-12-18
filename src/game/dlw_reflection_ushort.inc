/* Exact Win64 Player only. See PLAYER_OBJECT_REFLECTION.md for evidence.
 * The exports for several scalar widths share one implementation. The field
 * descriptor chooses the write width, so validate it before passing output. */
typedef const void* (__fastcall *DlumaFindFieldFn)(const void*, const char*);
typedef const char* (__fastcall *DlumaFieldNameFn)(const void*);
typedef int32_t (__fastcall *DlumaFieldTypeFn)(const void*);
typedef const char* (__fastcall *DlumaTypeNameFn)(int32_t);
typedef const void* (__fastcall *DlumaGetUShortFn)(const void*, const char*, uint16_t*);

typedef struct DlumaUShortBinding {
    DlumaFindFieldFn find;
    DlumaFieldNameFn name;
    DlumaFieldTypeFn type;
    DlumaTypeNameFn type_name;
    DlumaGetUShortFn get;
    const void* script_identity;
} DlumaUShortBinding;

static int dluma_ushort_bind(HMODULE engine, DlumaUShortBinding* binding)
{
    static const BYTE find_prefix[] = {0x48,0x89,0x5c,0x24,8,0x48,0x89,0x74,0x24,0x10,0x48,0x89,0x7c,0x24,0x18,0x80};
    static const BYTE name_prefix[] = {0x48,0x8b,0x51,0x10,0x48,0x8d,0x05,0x86,0x54,0x78,0,0x48,0x85,0xd2};
    static const BYTE type_prefix[] = {0x8b,0x41,0x20,0xc3};
    static const BYTE type_name_prefix[] = {0x83,0xf9,0xff,0x75,8,0x48,0x8d,5,0x9c,0xb5,0x43,0};
    static const BYTE get_prefix[] = {0x48,0x89,0x5c,0x24,8,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x20,0x48};
    static const BYTE identity_prefix[] = {0x48,0x8b,0xc1,0xc3};
    void* proc;
    if (!dluma_native_export_at(engine, "?FindField@CRTTI@@QEBAPEBVCRTTIField@@PEBD@Z",
            0x477620, find_prefix, sizeof(find_prefix), &proc)) return 0;
    binding->find = (DlumaFindFieldFn)proc;
    if (!dluma_native_export_at(engine, "?GetName@CRTTIField@@QEBAPEBDXZ",
            0xe1eb0, name_prefix, sizeof(name_prefix), &proc)) return 0;
    binding->name = (DlumaFieldNameFn)proc;
    if (!dluma_native_export_at(engine, "?GetType@CRTTIField@@QEBA?AW4ERTTIType@@XZ",
            0xacf40, type_prefix, sizeof(type_prefix), &proc)) return 0;
    binding->type = (DlumaFieldTypeFn)proc;
    if (!dluma_native_export_at(engine, "?GetRTTITypeName@@YAPEBDW4ERTTIType@@@Z",
            0x47f520, type_name_prefix, sizeof(type_name_prefix), &proc)) return 0;
    binding->type_name = (DlumaTypeNameFn)proc;
    if (!dluma_native_export_at(engine, "?GetFieldUShort@CRTTIObject@@QEBAPEBVCRTTIFieldUShort@@PEBDAEAG@Z",
            0x48a800, get_prefix, sizeof(get_prefix), &proc)) return 0;
    binding->get = (DlumaGetUShortFn)proc;
    if (!dluma_native_export_at(engine, "?GetScriptRTTIObject@CRTTIObject@@UEBAPEBV1@XZ",
            0x131b0, identity_prefix, sizeof(identity_prefix), &proc)) return 0;
    binding->script_identity = proc;
    return 1;
}

/* Match the inspected AI/HumanAI gameplay subobject, including the import
 * thunk used by the descriptor to recover the script receiver. */
static int dluma_ushort_receiver(const DlumaNativeIndexEntry* entry,
    const DlumaUShortBinding* binding, BYTE* game)
{
    static const BYTE thunk[] = {0xff,0x25,0xd8,0x84,0x0c,0x00};
    const DWORD table = dluma_native_streq(entry->class_name, "HumanAI") ? 0x15f76a8 : 0x14d9e98;
    return dluma_native_prod_resolve_base_interface(entry->object,
               ".?AVCRTTIObject@@", sizeof(".?AVCRTTIObject@@")) == entry->object &&
        dluma_native_image_range(game, table, 7 * sizeof(void*)) &&
        *(const void**)entry->object == game + table &&
        *(const void**)(game + table + 0x30) == game + 0x130889a &&
        dluma_native_prefix_matches(game + 0x130889a, thunk, sizeof(thunk)) &&
        dluma_native_image_range(game, 0x13d0d78, sizeof(void*)) &&
        *(const void**)(game + 0x13d0d78) == binding->script_identity;
}

static DlumaReflectionStatus dluma_ushort_descriptor(
    const DlumaUShortBinding* binding, const void* field, const char* name, BYTE* game)
{
    static const BYTE read_prefix[] = {0x48,0x89,0x5c,0x24,8,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,2,0x48,0x8b,0xf9};
    const BYTE* data = (const BYTE*)field;
    char label[DLUMA_LUA54_MAX_CLASS_NAME];
    int32_t kind;
    if (!field || !dluma_is_readable(field, 0x98) ||
        !dluma_native_bounded_copy_from_memory(binding->name(field), label, sizeof(label)) ||
        !dluma_native_streq(label, name)) return DLUMA_REFLECT_UNAVAILABLE;
    kind = binding->type(field);
    /* GetRTTITypeName indexes a table without a bounds check. */
    if (kind != 4 ||
        !dluma_native_bounded_copy_from_memory(binding->type_name(kind), label, sizeof(label)) ||
        !dluma_native_streq(label, "ushort")) return DLUMA_REFLECT_WRONG_TYPE;
    /* Confirm the registered direct member and refuse callback-backed
     * descriptors. The displacement is a guard, never a value accessor. */
    if (*(const void* const*)data != game + 0x1464968 ||
        !dluma_native_image_range(game, 0x1464968, 23 * sizeof(void*)) ||
        *(const void**)(game + 0x1464968 + 0xb0) != game + 0xad00 ||
        !dluma_native_prefix_matches(game + 0xad00, read_prefix, sizeof(read_prefix)) ||
        *(const int32_t*)(data + 0x80) != 3680 ||
        *(const void* const*)(data + 0x90) != NULL) return DLUMA_REFLECT_UNAVAILABLE;
    return DLUMA_REFLECT_OK;
}

static DlumaReflectionStatus dluma_reflect_copy_ushort(
    const DlumaReflectionScope* scope, const DlumaNativeIndexEntry* entry,
    const DlumaFieldDeclaration* row, uint16_t* out)
{
    const DlumaNativeProductionBackend* p = &g_dluma_native.production;
    DlumaUShortBinding binding = {0};
    BYTE* game = p->gamedll_base;
    const void* rtti;
    const void* field;
    DlumaReflectionStatus status;
    unsigned i;
    struct { uint16_t word; uint16_t guard[7]; } copies[2];

    if (!dluma_native_streq(row->type, "ushort")) return DLUMA_REFLECT_WRONG_TYPE;
    if (!dluma_native_streq(row->field_class, "AI") ||
        !dluma_native_streq(row->name, "m_CrowdSpawnPlaceId") ||
        !(dluma_native_streq(entry->class_name, "AI") ||
          dluma_native_streq(entry->class_name, "HumanAI"))) return DLUMA_REFLECT_UNAVAILABLE;
    if (!g_dluma_native.production_backend || !game ||
        !dluma_ushort_bind(p->engine, &binding) ||
        !dluma_ushort_receiver(entry, &binding, game)) return DLUMA_REFLECT_UNAVAILABLE;

    rtti = dluma_native_prod_igsobject_gameplay_rtti(entry->object);
    if (!rtti || !dluma_native_image_range(game, 0x1d15870, 0x119) ||
        !dluma_is_readable(rtti, 0x119) || !dluma_reflect_current(scope))
        return DLUMA_REFLECT_UNAVAILABLE;
    field = binding.find(rtti, row->name);
    if (!field || field != binding.find(game + 0x1d15870, row->name))
        return DLUMA_REFLECT_UNAVAILABLE;
    memset(copies, 0xa5, sizeof(copies));
    copies[1].word = 0x5a5a;
    for (i = 0; i < 2; ++i) {
        unsigned j;
        if (!dluma_reflect_same_receiver(scope, entry) ||
            !dluma_ushort_receiver(entry, &binding, game) ||
            dluma_native_prod_igsobject_gameplay_rtti(entry->object) != rtti ||
            binding.find(rtti, row->name) != field) return DLUMA_REFLECT_STALE;
        status = dluma_ushort_descriptor(&binding, field, row->name, game);
        if (status != DLUMA_REFLECT_OK) return status;
        if (!dluma_reflect_current(scope)) return DLUMA_REFLECT_STALE;
        if (binding.get(entry->object, row->name, &copies[i].word) != field)
            return DLUMA_REFLECT_UNAVAILABLE;
        for (j = 0; j < DLUMA_ARRAY_COUNT(copies[i].guard); ++j)
            if (copies[i].guard[j] != 0xa5a5) return DLUMA_REFLECT_UNAVAILABLE;
    }
    if (!dluma_reflect_same_receiver(scope, entry) ||
        !dluma_reflect_level_current(scope) ||
        dluma_reflect_access(scope->owner, scope->key) != DLUMA_REFLECT_OK ||
        binding.find(rtti, row->name) != field) return DLUMA_REFLECT_STALE;
    if (copies[0].word != copies[1].word) return DLUMA_REFLECT_UNAVAILABLE;
    *out = copies[0].word;
    return DLUMA_REFLECT_OK;
}
