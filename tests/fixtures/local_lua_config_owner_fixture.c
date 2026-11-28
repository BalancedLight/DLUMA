/* Compile actual registry, parser, digest, and local owner handoff against
 * in-memory fixture I/O. No filesystem preference or package mutation. */
#include <assert.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <stdint.h>

#define DLUMA_COMMON_H
#define DLUMA_SHA256_HEX_CAPACITY 65U
#define DLUMA_MAX_LUA_FILES 256U
#define DLUMA_MAX_WPATH 1024U
#define DLUMA_ARRAY_COUNT(a) ((unsigned int)(sizeof(a)/sizeof((a)[0])))
typedef size_t SIZE_T;
typedef uint8_t BYTE;
typedef uint16_t WCHAR;
typedef uint32_t DWORD;
typedef int32_t LONG;
typedef int64_t LONGLONG;
typedef uint64_t ULONGLONG;
typedef struct DlumaLuaMetadata {
    char registry_key[65], storage_key[65], metadata_fingerprint[65], config_schema_fingerprint[65];
    char manifest_sha256[65], lock_sha256[65], content_sha256[65];
    unsigned int config_available, scope;
} DlumaLuaMetadata;
#include "dlw_native_mod_config.h"
#include "core/dlw_mod_package_runtime.h"
#include "core/dlw_mod_owner.h"

#define DLUMA_LUA_SCOPE_GLOBAL DLUMA_SCOPE_GLOBAL
#define DLUMA_LUA_SCOPE_PROJECT DLUMA_SCOPE_PROJECT
#define DLUMA_LUA_SCOPE_MAP DLUMA_SCOPE_MAP
#define dluma_stricmp strcasecmp
#define dluma_alloc malloc
#define dluma_free free
static char dluma_ascii_lower(char c) { return c>='A' && c<='Z' ? (char)(c+('a'-'A')) : c; }
static void dluma_str_copy(char* dst,unsigned int n,const char* text)
{
    size_t length=strlen(text);
    if (!n) return;
    if (length>=n) length=n-1U;
    memcpy(dst,text,length);
    dst[length]=0;
}
static void dluma_lua_config_lock(volatile LONG* lock) { assert(!*lock); *lock=1; }
static void dluma_lua_config_unlock(volatile LONG* lock) { assert(*lock); *lock=0; }

typedef struct DlumaGameHostState {
    unsigned int magic;
    DlumaModOwner* owner;
    DlumaModConfigIdentity config_identity;
    DlumaLuaConfigSchema* config_schema;
} DlumaGameHostState;
typedef struct DlumaGameHostContext {
    uint32_t struct_size, struct_version;
    void* state;
} DlumaGameHostContext;
#define DLUMA_GAME_HOST_CONTEXT_VERSION 1U
#define DLUMA_GAME_HOST_STATE_MAGIC 0x48474c44UL

static char options_a[] =
    "{\"schemaVersion\":1,\"categories\":[{\"id\":\"general\",\"name\":\"General\","
    "\"settings\":[{\"key\":\"speed\",\"name\":\"Speed\",\"description\":\"Old owner.\","
    "\"type\":\"integer\",\"default\":5,\"min\":0,\"max\":10,\"step\":1}]}]}";
static char options_b[] =
    "{\"schemaVersion\":1,\"categories\":[{\"id\":\"general\",\"name\":\"General\","
    "\"settings\":[{\"key\":\"speed\",\"name\":\"Speed\",\"description\":\"New owner.\","
    "\"type\":\"integer\",\"default\":8,\"min\":0,\"max\":10,\"step\":1}]}]}";
static char invalid_json[] = "{bad";
static char* package_config_bytes=options_a;
static unsigned int artifact_reads, artifact_releases;
static int artifact_changed;

DlumaStatus dluma_mod_package_read_artifact(
    const DlumaModPackageSnapshot* approved, const char* path, unsigned int kind,
    unsigned int limit, DlumaModArtifactSnapshot* out)
{
    ++artifact_reads;
    assert(approved->valid && !strcmp(path,"config.dluma.json"));
    assert(approved->manifest.configuration_schema == path);
    assert(kind==DLUMA_MOD_ARTIFACT_CONFIGURATION && limit==64U*1024U);
    assert(out->struct_size==sizeof(*out));
    if (artifact_changed) return DLUMA_STATUS_CHANGED_SINCE_APPROVAL;
    out->bytes=(unsigned char*)package_config_bytes;
    out->size=(unsigned int)strlen(package_config_bytes);
    return DLUMA_STATUS_OK;
}

void dluma_mod_artifact_release(DlumaModArtifactSnapshot* artifact)
{
    ++artifact_releases;
    artifact->bytes=NULL;
}

#include "local_config_owner_production.inc"

static void fill(char out[65],char value)
{
    memset(out,value,64);
    out[64]=0;
}

static void seed(DlumaLuaMetadata* m,DlumaModPackageSnapshot* p,
                 unsigned int scope,char registry,char package_hash,const DlumaLuaConfigSchema* schema)
{
    memset(m,0,sizeof(*m));
    memset(p,0,sizeof(*p));
    m->scope=scope;
    m->config_available=1;
    fill(m->registry_key,registry);
    fill(m->storage_key,registry);
    fill(m->metadata_fingerprint,package_hash);
    fill(m->manifest_sha256,package_hash);
    fill(m->lock_sha256,'c');
    fill(m->content_sha256,'d');
    strcpy(m->config_schema_fingerprint,schema->fingerprint);
    p->valid=1;
    p->manifest.language=DLUMA_MOD_LANGUAGE_LUA;
    p->manifest.scope=scope;
    strcpy(p->manifest.configuration_schema,"config.dluma.json");
    strcpy(p->manifest_sha256,m->manifest_sha256);
    strcpy(p->lock_sha256,m->lock_sha256);
    strcpy(p->entry_sha256,m->content_sha256);
}

static int snapshot_global(const DlumaLuaMetadata* m,DlumaLuaConfigSchema* out)
{
    return dluma_lua_config_snapshot(m->registry_key,m->metadata_fingerprint,
                                    m->config_schema_fingerprint,out);
}

int main(void)
{
    static DlumaLuaConfigSchema a,b,out;
    static DlumaModPackageSnapshot local_package,global_package,removed_package,replacement_package;
    DlumaLuaMetadata local,global,removed,replacement,bad;
    DlumaModOwner owner={0},new_owner={0};
    DlumaModConfigIdentity expected={0},new_expected={0},wrong;
    DlumaGameHostState host={0},new_host={0};
    DlumaGameHostContext context={sizeof(context),DLUMA_GAME_HOST_CONTEXT_VERSION,&host};
    DlumaGameHostContext new_context={sizeof(new_context),DLUMA_GAME_HOST_CONTEXT_VERSION,&new_host};
    unsigned int reads;

    assert(dluma_mod_config_parse_json(options_a,(unsigned int)strlen(options_a),&a,NULL,0));
    assert(dluma_mod_config_parse_json(options_b,(unsigned int)strlen(options_b),&b,NULL,0));
    assert(strcmp(a.fingerprint,b.fingerprint) && a.settings[0].default_integer==5);
    seed(&local,&local_package,DLUMA_SCOPE_MAP,'a','1',&a);
    seed(&global,&global_package,DLUMA_SCOPE_GLOBAL,'b','2',&a);
    seed(&removed,&removed_package,DLUMA_SCOPE_GLOBAL,'c','3',&b);
    assert(dluma_lua_config_publish(&global,&a) && dluma_lua_config_publish(&removed,&b));
    dluma_lua_config_prune(&global,1); /* Global refresh before owner activation. */
    assert(snapshot_global(&global,&out) && !snapshot_global(&removed,&out));
    assert(!snapshot_global(&local,&out)); /* Local does not need a registry row. */
    owner.scope=DLUMA_SCOPE_MAP;
    owner.state=DLUMA_MOD_OWNER_ACTIVE;
    owner.language=DLUMA_MOD_LANGUAGE_LUA;
    owner.owner_id=11;
    host.magic=DLUMA_GAME_HOST_STATE_MAGIC;
    host.owner=&owner;
    dluma_mod_config_identity_from_lua(&local,&expected);
    host.config_identity=expected;
    host.config_schema=dluma_lua_runtime_load_local_config_schema(&local_package,&local);
    assert(host.config_schema && artifact_reads==1 && artifact_releases==1);
    assert(dluma_game_host_context_copy_local_config_schema(&context,&owner,&expected,&out));
    puts("[PASS] locked local schema loads after global-only pruning; removed global stays pruned");

    dluma_lua_config_prune(NULL,0); /* Empty global refresh with the owner already active. */
    assert(!snapshot_global(&global,&out));
    assert(dluma_game_host_context_copy_local_config_schema(&context,&owner,&expected,&out));
    assert(out.settings[0].default_integer==5);
    out.settings[0].default_integer=-1;
    assert(dluma_game_host_context_copy_local_config_schema(&context,&owner,&expected,&out));
    assert(out.settings[0].default_integer==5 && artifact_reads==1);
    puts("[PASS] active owner survives empty global refresh and detached reads do not open packages");

    wrong=expected;
    fill(wrong.registry_key,'e');
    assert(!dluma_game_host_context_copy_local_config_schema(&context,&owner,&wrong,&out));
    wrong=expected;
    fill(wrong.metadata_fingerprint,'e');
    assert(!dluma_game_host_context_copy_local_config_schema(&context,&owner,&wrong,&out));
    wrong=expected;
    fill(wrong.storage_key,'e');
    assert(!dluma_game_host_context_copy_local_config_schema(&context,&owner,&wrong,&out));
    wrong=expected;
    fill(wrong.config_schema_fingerprint,'e');
    assert(!dluma_game_host_context_copy_local_config_schema(&context,&owner,&wrong,&out));
    assert(!dluma_game_host_context_copy_local_config_schema(&context,&new_owner,&expected,&out));
    puts("[PASS] wrong owner, registry, storage namespace, metadata and schema all reject");

    bad=local;
    fill(bad.manifest_sha256,'0');
    assert(!dluma_lua_runtime_load_local_config_schema(&local_package,&bad));
    bad=local;
    fill(bad.lock_sha256,'0');
    assert(!dluma_lua_runtime_load_local_config_schema(&local_package,&bad));
    bad=local;
    fill(bad.content_sha256,'0');
    assert(!dluma_lua_runtime_load_local_config_schema(&local_package,&bad));
    bad=local;
    bad.scope=DLUMA_SCOPE_PROJECT;
    assert(!dluma_lua_runtime_load_local_config_schema(&local_package,&bad));
    assert(artifact_reads==1);
    puts("[PASS] changed manifest, lock, entry or scope rejected before artifact I/O");

    package_config_bytes=invalid_json;
    assert(!dluma_lua_runtime_load_local_config_schema(&local_package,&local));
    package_config_bytes=options_b; /* syntactically valid but not discovery's expected schema */
    assert(!dluma_lua_runtime_load_local_config_schema(&local_package,&local));
    artifact_changed=1;
    assert(!dluma_lua_runtime_load_local_config_schema(&local_package,&local));
    artifact_changed=0;
    assert(artifact_reads==4 && artifact_releases==4);
    puts("[PASS] malformed, changed and wrong-fingerprint artifacts fail without fallback");

    owner.state=DLUMA_MOD_OWNER_REVOKING;
    assert(!dluma_game_host_context_copy_local_config_schema(&context,&owner,&expected,&out));
    dluma_free(host.config_schema); /* mirrors the owning host's actual free boundary */
    context.state=NULL;
    assert(!dluma_game_host_context_copy_local_config_schema(&context,&owner,&expected,&out));
    seed(&replacement,&replacement_package,DLUMA_SCOPE_MAP,'a','4',&b);
    new_owner=owner;
    new_owner.owner_id=12; new_owner.state=DLUMA_MOD_OWNER_ACTIVE;
    new_host.magic=DLUMA_GAME_HOST_STATE_MAGIC;
    new_host.owner=&new_owner;
    dluma_mod_config_identity_from_lua(&replacement,&new_expected);
    new_host.config_identity=new_expected;
    new_host.config_schema=dluma_lua_runtime_load_local_config_schema(&replacement_package,&replacement);
    assert(new_host.config_schema);
    assert(!dluma_game_host_context_copy_local_config_schema(&new_context,&new_owner,&expected,&out));
    assert(!dluma_game_host_context_copy_local_config_schema(&new_context,&owner,&new_expected,&out));
    assert(dluma_game_host_context_copy_local_config_schema(&new_context,&new_owner,&new_expected,&out));
    assert(out.settings[0].default_integer==8);
    puts("[PASS] retired owner cannot read; replacement in the same namespace gets only its own schema");

    reads=artifact_reads;
    seed(&replacement,&replacement_package,DLUMA_SCOPE_PROJECT,'a','5',&b);
    dluma_free(new_host.config_schema);
    new_owner.scope=DLUMA_SCOPE_PROJECT;
    dluma_mod_config_identity_from_lua(&replacement,&new_expected);
    new_host.config_identity=new_expected;
    new_host.config_schema=dluma_lua_runtime_load_local_config_schema(&replacement_package,&replacement);
    assert(new_host.config_schema && artifact_reads==reads+1);
    assert(dluma_game_host_context_copy_local_config_schema(&new_context,&new_owner,&new_expected,&out));
    assert(out.settings[0].default_integer==8);
    dluma_free(new_host.config_schema);
    dluma_lua_config_shutdown();
    puts("[PASS] project Lua uses the same private approved schema path");
    return 0;
}
