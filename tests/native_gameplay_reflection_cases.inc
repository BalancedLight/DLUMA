/* Exercise the actual handle table, owner authorization and map lifecycle. */
#include "../src/game/dlw_object_reflection.h"
#include "../src/dlw_frontend_level.h"

static ULONGLONG g_reflection_frame;
static int g_reflection_frontend;

ULONGLONG dluma_engine_game_frame_route_token(const DlumaEngineState* state)
{
    (void)state;
    return g_reflection_frame;
}

int dluma_frontend_level_name_is_frontend(const char* map)
{
    (void)map;
    return g_reflection_frontend;
}

typedef struct ReflectionFixture {
    FakeWorld world;
    DlumaModOwner owner;
    DlumaReflectionQuery query;
    DlumaReflectionReply reply;
    int advance_owner;
    int advance_frame;
    int replace_receiver;
} ReflectionFixture;

static int fake_reflection_is_a(void* user, void* object, const char* name)
{
    /* The backend user is the fixture's first member, FakeWorld. */
    ReflectionFixture* f = (ReflectionFixture*)user;
    FakeObject* actor = (FakeObject*)object;
    int result = fake_object_is_a(user, object, name);
    if (f->advance_owner) dluma_mod_owner_advance_scope(&f->owner, f->owner.map_generation);
    if (f->advance_frame) ++g_reflection_frame;
    if (f->replace_receiver) actor->complete_object = &f->world.objects[1];
    if ((fake_streq(actor->dynamic_class, "DerivedActor") ||
         fake_streq(actor->dynamic_class, "HumanAI")) && fake_streq(name, "AI")) return 1;
    return result;
}

static int reflection_find(ReflectionFixture* f, const char* name)
{
    DlumaGameObject found;
    DlumaGameError error;
    if (!fake_find(f->owner.owner_id, f->owner.map_generation, name, "", &found, &error))
        return 0;
    f->query.handle.owner_id = found.owner_id;
    f->query.handle.handle_id = found.handle_id;
    f->query.handle.generation = found.map_generation;
    f->query.handle.kind = 1U;
    return 1;
}

static int reflection_begin(ReflectionFixture* f)
{
    const uint32_t access = DLUMA_ACCESS_WORLD_QUERY;
    DlumaModOwnerDefinition owner = {0};
    DlumaNativeGameplayBackend backend;
    memset(f, 0, sizeof(*f));
    owner.struct_size = sizeof(owner);
    owner.struct_version = DLUMA_MOD_OWNER_STRUCT_VERSION;
    owner.owner_id = 11;
    owner.language = DLUMA_MOD_LANGUAGE_NATIVE;
    owner.scope = DLUMA_SCOPE_MAP;
    owner.map_generation = 41;
    owner.game_thread_id = GetCurrentThreadId();
    owner.stable_id.data = "fixture";
    owner.stable_id.size = 7;
    owner.access_ids = &access;
    owner.access_count = 1;
    CHECK(dluma_mod_owner_initialize(&f->owner, &owner) == DLUMA_STATUS_OK);
    fake_init_world(&f->world);
    fake_init_object(&f->world, 0, 10, "Actor", "AI");
    fake_init_object(&f->world, 1, 11, "Derived", "DerivedActor");
    fake_init_object(&f->world, 3, 13, "Child", "AI");
    f->world.objects[3].level = f->world.same_map_level;
    backend = fake_backend(&f->world, DLUMA_NATIVE_READY_WORLD_FIND);
    backend.object_is_a = fake_reflection_is_a;
    CHECK(dluma_native_gameplay_start_with_backend(&backend));
    fake_change_generation(&f->world, owner.map_generation);
    CHECK(fake_scan_to_terminal());
    CHECK(reflection_find(f, "Actor"));
    dluma_str_copy(f->query.ancestor, sizeof(f->query.ancestor), "IGSObject");
    dluma_str_copy(f->query.field_name, sizeof(f->query.field_name), "m_CrowdSpawnPlaceId");
    g_reflection_frame = 7;
    g_fake_exact_player = g_fake_authoritative_frame = 1;
    return 1;
}

static void reflection_end(void)
{
    g_reflection_frame = 0;
    g_reflection_frontend = 0;
    g_fake_exact_player = g_fake_authoritative_frame = g_fake_map_exiting = 0;
    dluma_native_gameplay_stop();
}

static int reflection_fails(ReflectionFixture* f, DlumaReflectionStatus expected)
{
    DlumaReflectionReply empty = {0};
    DlumaReflectionStatus actual;
    memset(&f->reply, 0xA5, sizeof(f->reply));
    actual = dluma_native_gameplay_reflect(&f->owner, &f->query, &f->reply);
    if (actual != expected) fprintf(stderr, "expected %d, got %d\n", (int)expected, (int)actual);
    return actual == expected && !memcmp(&empty, &f->reply, sizeof(empty));
}

static int ushort_fails(ReflectionFixture* f, DlumaReflectionStatus expected)
{
    DlumaReflectionUShortReply result;
    DlumaReflectionUShortReply zero;
    memset(&result, 0x77, sizeof(result));
    memset(&zero, 0, sizeof(zero));
    return dluma_native_gameplay_reflect_ushort(&f->owner, &f->query, &result) == expected &&
        !memcmp(&zero, &result, sizeof(result));
}

static int case_reflection_copied_declaration(void)
{
    ReflectionFixture f;
    DlumaReflectionReply saved;
    CHECK(reflection_begin(&f));
    CHECK(dluma_native_gameplay_reflect(&f.owner, &f.query, &f.reply) == DLUMA_REFLECT_OK);
    CHECK(f.reply.is_a && fake_streq(f.reply.ancestor, "IGSObject") &&
        fake_streq(f.reply.class_name, "AI") && f.reply.map_generation == 41 &&
        fake_streq(f.reply.field_class, "AI") && fake_streq(f.reply.field_name, "m_CrowdSpawnPlaceId") &&
        fake_streq(f.reply.dictionary_type, "ushort"));
    /* A valid declaration without a verified native binding has no value. */
    CHECK(ushort_fails(&f, DLUMA_REFLECT_UNAVAILABLE));
    saved = f.reply;
    CHECK(reflection_find(&f, "Derived"));
    dluma_str_copy(f.query.field_class, sizeof(f.query.field_class), "AI");
    dluma_str_copy(f.query.expected_type, sizeof(f.query.expected_type), "ushort");
    CHECK(dluma_native_gameplay_reflect(&f.owner, &f.query, &f.reply) == DLUMA_REFLECT_OK);
    CHECK(f.reply.is_a && fake_streq(f.reply.class_name, "DerivedActor") &&
        fake_streq(f.reply.field_class, "AI") && fake_streq(f.reply.dictionary_type, "ushort"));
    CHECK(reflection_find(&f, "DLUMA_LocalA"));
    CHECK(reflection_fails(&f, DLUMA_REFLECT_WRONG_CLASS));
    CHECK(ushort_fails(&f, DLUMA_REFLECT_WRONG_CLASS));
    dluma_str_copy(f.query.ancestor, sizeof(f.query.ancestor), "AI");
    f.query.field_class[0] = f.query.field_name[0] = f.query.expected_type[0] = 0;
    CHECK(dluma_native_gameplay_reflect(&f.owner, &f.query, &f.reply) == DLUMA_REFLECT_OK);
    CHECK(!f.reply.is_a && fake_streq(f.reply.class_name, "ModelObject") &&
        !f.reply.field_name[0] && !f.reply.dictionary_type[0]);
#if defined(DLUMA_REFLECTION_PRIVATE_DICTIONARY)
    dluma_str_copy(f.query.field_name, sizeof(f.query.field_name), "m_sMeshName");
    CHECK(dluma_native_gameplay_reflect(&f.owner, &f.query, &f.reply) == DLUMA_REFLECT_OK);
    CHECK(fake_streq(f.reply.dictionary_type, "string"));
#endif
    reflection_end();
    CHECK(fake_streq(saved.class_name, "AI") && fake_streq(saved.dictionary_type, "ushort"));
    return 1;
}

static int case_reflection_invalid_queries(void)
{
    ReflectionFixture f;
    uint32_t calls;
    CHECK(reflection_begin(&f));
    dluma_str_copy(f.query.expected_type, sizeof(f.query.expected_type), "float");
    CHECK(reflection_fails(&f, DLUMA_REFLECT_WRONG_TYPE));
    CHECK(ushort_fails(&f, DLUMA_REFLECT_WRONG_TYPE));
    f.query.field_name[0] = 'M';
    CHECK(reflection_fails(&f, DLUMA_REFLECT_UNKNOWN_FIELD));
    CHECK(ushort_fails(&f, DLUMA_REFLECT_UNKNOWN_FIELD));
    calls = f.world.object_by_id_calls;
    f.query.field_name[0] = 0;
    CHECK(reflection_fails(&f, DLUMA_REFLECT_INVALID));
    CHECK(ushort_fails(&f, DLUMA_REFLECT_INVALID));
    f.query.expected_type[0] = 0;
    dluma_str_copy(f.query.field_name, sizeof(f.query.field_name), "a.b");
    CHECK(reflection_fails(&f, DLUMA_REFLECT_INVALID));
    memset(f.query.field_name, 'x', sizeof(f.query.field_name));
    CHECK(reflection_fails(&f, DLUMA_REFLECT_INVALID));
    f.query.field_name[0] = 0;
    f.query.handle.kind = 2U;
    CHECK(reflection_fails(&f, DLUMA_REFLECT_INVALID));
    CHECK(f.world.object_by_id_calls == calls);
    reflection_end();
    return 1;
}

static int case_reflection_owner_and_exports(void)
{
    ReflectionFixture f;
    DlumaNativeGameplayBackend backend;
    uint32_t calls;
    CHECK(reflection_begin(&f));
    calls = f.world.object_by_id_calls;
    g_fake_exact_player = 0;
    CHECK(reflection_fails(&f, DLUMA_REFLECT_UNSUPPORTED_BUILD));
    g_fake_exact_player = 1;
    g_fake_authoritative_frame = 0;
    CHECK(reflection_fails(&f, DLUMA_REFLECT_WRONG_THREAD));
    g_fake_authoritative_frame = 1;
    f.owner.access_count = 0;
    CHECK(reflection_fails(&f, DLUMA_REFLECT_DENIED));
    CHECK(ushort_fails(&f, DLUMA_REFLECT_DENIED));
    f.owner.access_count = 1;
    ++f.query.handle.owner_id;
    CHECK(reflection_fails(&f, DLUMA_REFLECT_FOREIGN_HANDLE));
    CHECK(ushort_fails(&f, DLUMA_REFLECT_FOREIGN_HANDLE));
    ++f.owner.owner_id; /* Forging the request owner cannot adopt another owner's handle. */
    CHECK(reflection_fails(&f, DLUMA_REFLECT_FOREIGN_HANDLE));
    --f.owner.owner_id;
    --f.query.handle.owner_id;
    ++f.query.handle.handle_id;
    CHECK(reflection_fails(&f, DLUMA_REFLECT_UNKNOWN_HANDLE));
    CHECK(f.world.object_by_id_calls == calls);
    --f.query.handle.handle_id;
    backend = fake_backend(&f.world, DLUMA_NATIVE_READY_WORLD_FIND);
    backend.object_is_a = NULL;
    CHECK(dluma_native_gameplay_start_with_backend(&backend));
    fake_change_generation(&f.world, 41);
    CHECK(fake_scan_to_terminal() && reflection_find(&f, "Actor"));
    CHECK(reflection_fails(&f, DLUMA_REFLECT_UNAVAILABLE));
    backend.object_is_a = fake_object_is_a;
    backend.object_class = NULL;
    CHECK(dluma_native_gameplay_start_with_backend(&backend));
    CHECK(reflection_fails(&f, DLUMA_REFLECT_UNAVAILABLE));
    dluma_mod_owner_begin_revoke(&f.owner);
    CHECK(reflection_fails(&f, DLUMA_REFLECT_DENIED));
    reflection_end();
    return 1;
}

static int case_reflection_receiver_changed(void)
{
    ReflectionFixture f;
    FakeObject* actor;
    CHECK(reflection_begin(&f));
    actor = &f.world.objects[0];
    actor->rtti_valid = 0;
    CHECK(reflection_fails(&f, DLUMA_REFLECT_STALE));
    actor->rtti_valid = 1;
    actor->dynamic_class = "ModelObject";
    CHECK(reflection_fails(&f, DLUMA_REFLECT_STALE));
    actor->dynamic_class = "AI";
    actor->level = f.world.foreign_level;
    CHECK(reflection_fails(&f, DLUMA_REFLECT_STALE));
    actor->level = f.world.level;
    f.replace_receiver = 1;
    CHECK(reflection_fails(&f, DLUMA_REFLECT_STALE));
    CHECK(actor->complete_object == &f.world.objects[1]);
    f.replace_receiver = 0;
    actor->complete_object = actor;
    CHECK(reflection_find(&f, "Child"));
    CHECK(reflection_fails(&f, DLUMA_REFLECT_STALE));
    reflection_end();
    return 1;
}

static int case_reflection_map_retirement(void)
{
    ReflectionFixture f;
    DlumaObjectHandle old;
    CHECK(reflection_begin(&f));
    old = f.query.handle;
    g_reflection_frontend = 1;
    CHECK(reflection_fails(&f, DLUMA_REFLECT_STALE));
    g_reflection_frontend = 0;
    f.advance_frame = 1;
    CHECK(reflection_fails(&f, DLUMA_REFLECT_STALE));
    f.advance_frame = 0;
    f.advance_owner = 1;
    CHECK(reflection_fails(&f, DLUMA_REFLECT_STALE));
    f.advance_owner = 0;
    g_fake_map_exiting = 1;
    CHECK(reflection_fails(&f, DLUMA_REFLECT_STALE));
    g_fake_map_exiting = 0;
    f.world.active_level_available = 0;
    CHECK(reflection_fails(&f, DLUMA_REFLECT_STALE));
    f.world.active_level_available = 1;
    f.world.world_find_epoch_generation = 41;
    f.world.world_find_epoch_change_on_is_a = 1;
    CHECK(reflection_fails(&f, DLUMA_REFLECT_STALE));
    CHECK(fake_scan_to_terminal());
    CHECK(reflection_fails(&f, DLUMA_REFLECT_STALE));
    CHECK(reflection_find(&f, "Actor") && f.query.handle.handle_id != old.handle_id);
    dluma_str_copy(f.world.map, sizeof(f.world.map), "another_map");
    CHECK(reflection_fails(&f, DLUMA_REFLECT_STALE));
    fake_change_generation(&f.world, 42);
    CHECK(fake_scan_to_terminal());
    CHECK(reflection_fails(&f, DLUMA_REFLECT_STALE));
    dluma_mod_owner_advance_scope(&f.owner, 42);
    CHECK(reflection_fails(&f, DLUMA_REFLECT_STALE));
    CHECK(ushort_fails(&f, DLUMA_REFLECT_STALE));
    f.query.handle.generation = 42;
    CHECK(reflection_fails(&f, DLUMA_REFLECT_STALE));
    CHECK(ushort_fails(&f, DLUMA_REFLECT_STALE));
    CHECK(reflection_find(&f, "Actor"));
    CHECK(dluma_native_gameplay_reflect(&f.owner, &f.query, &f.reply) == DLUMA_REFLECT_OK);
    CHECK(f.reply.map_generation == 42);
    reflection_end();
    return 1;
}
