"""Portable checks on the actual registry, parser and local host handoff."""
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]


def source(name):
    return (ROOT / "src" / name).read_text(encoding="utf-8")


def between(text, start, end):
    begin = text.index(start)
    return text[begin:text.index(end, begin)]


def function(text, start):
    offset = text.index(start)
    return text[offset:text.index("\n}\n", offset)+3]


def test_local_lua_config_owner_production_fixture():
    config = source("dlw_lua_config.c")
    sha = source("dlw_sha256.c")
    common = source("dlw_common.h")
    host = source("game/dlw_game_host_context.c")
    runtime = source("dlw_lua_runtime.c")
    production = "\n".join((
        between(common, "typedef struct DlumaSha256Context", "/* Immutable loader-owned"),
        between(sha, "static DWORD dluma_sha256_rotr", "void dluma_sha256_bytes_hex"),
        between(config, "typedef struct DlumaLuaConfigRegistrySlot", "typedef struct DlumaLuaConfigDirectoryGuard"),
        between(config, "static int dluma_lua_config_hex_key_valid", "static int dluma_lua_config_registry_matches_locked"),
        between(config, "void dluma_mod_config_prune_owner", "int dluma_lua_config_find_setting"),
        source("dlw_native_mod_config.c"),
        function(host, "static DlumaGameHostState* dluma_game_host_state"),
        function(host, "int dluma_game_host_context_copy_local_config_schema"),
        function(runtime, "static DlumaLuaConfigSchema* dluma_lua_runtime_load_local_config_schema"),
    ))
    with tempfile.TemporaryDirectory() as temp:
        directory = Path(temp)
        (directory / "local_config_owner_production.inc").write_text(production, encoding="utf-8")
        exe = directory / "local-config-owner"
        subprocess.run([
            os.environ.get("CC", "cc"), "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror",
            "-I", str(ROOT / "src"), "-I", str(directory),
            str(ROOT / "tests/fixtures/local_lua_config_owner_fixture.c"), "-o", str(exe),
        ], check=True)
        result = subprocess.run([str(exe)], check=True, capture_output=True, text=True)
        print(result.stdout, end="")
        assert result.stdout.count("[PASS]") == 7


def test_exact_runtime_handoff_and_cleanup_are_scoped():
    runtime = source("dlw_lua_runtime.c")
    discovery = source("dlw_lua_discovery.c")
    host = source("game/dlw_game_host_context.c")
    resolve = between(runtime, "static DlumaLuaConfigSchema* dluma_lua_runtime_config_resolve",
                      "static int dluma_lua_runtime_config_get")
    assert "if (slot->metadata.scope == DLUMA_LUA_SCOPE_GLOBAL)" in resolve
    assert "dluma_lua_config_snapshot(" in resolve
    assert "dluma_game_host_context_copy_local_config_schema(" in resolve
    assert "dluma_lua_config_read(" in resolve
    describe = between(runtime, "static int dluma_lua_runtime_config_describe",
                       "static int dluma_lua_runtime_xui_timeline_snapshot")
    assert describe.index("DLUMA_ACCESS_CONFIGURATION_READ") < describe.index("dluma_lua_runtime_config_resolve(")
    initialize = between(runtime, "static int dluma_lua_runtime_initialize_api",
                         "static int dluma_lua_runtime_create_slot")
    assert "dluma_lua_runtime_load_local_config_schema(&slot->api_package, metadata)" in initialize
    assert "host_definition.config_schema = local_schema" in initialize
    assert initialize.index("dluma_game_host_context_initialize(") < initialize.index("dluma_free(local_schema)")
    create = between(runtime, "static int dluma_lua_runtime_create_slot", "static int dluma_lua_runtime_metadata_matches")
    assert create.index("dluma_mod_package_discover(") < create.index("dluma_lua_runtime_initialize_api(")
    assert "source_artifact.sha256" in create
    assert "out->scope == DLUMA_LUA_SCOPE_GLOBAL &&\n                    !dluma_lua_config_publish" in discovery
    assert "dluma_lua_config_prune(next, next_count)" in discovery
    revoke = between(host, "void dluma_game_host_context_revoke(", "void dluma_game_host_context_advance_scope(")
    assert "dluma_free(state->config_schema)" in revoke
    assert "slot->metadata.scope !=\n                    DLUMA_LUA_SCOPE_GLOBAL" in runtime
    print("[PASS] exact owner handoff, authorization and game-host release wired; global event/prune unchanged")


if __name__ == "__main__":
    test_local_lua_config_owner_production_fixture()
    test_exact_runtime_handoff_and_cleanup_are_scoped()
