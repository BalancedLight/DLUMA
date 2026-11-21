from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[1]


def test_preflight_and_runtime_share_every_player_policy_mapping():
    runtime = (ROOT / 'src/dlw_lua_runtime.c').read_text()
    block = runtime.split('#define DLUMA_LOCAL_PERMISSION_PAIRS(X)', 1)[1].split(
        'static uint32_t dluma_lua_runtime_local_policy_permissions', 1
    )[0]
    pairs = re.findall(r'X\(DLUMA_LOCAL_LUA_POLICY_(\w+), DLUMA_LUA54_PERMISSION_(\w+)\)', block)
    assert len(pairs) == 14
    assert all(policy == permission for policy, permission in pairs)
    assert len({policy for policy, _ in pairs}) == len(pairs)
    assert 'DLUMA_LOCAL_PERMISSION_PAIRS(DLUMA_APPLY_LOCAL_POLICY)' in runtime
    assert 'DLUMA_LOCAL_PERMISSION_PAIRS(DLUMA_REQUESTED_LOCAL_POLICY)' in runtime


def test_preflight_reads_only_manifests_and_limits_work():
    source = (ROOT / 'src/dlw_lua_discovery.c').read_text()
    preflight = source.split('static int dluma_lua_preflight_directory(', 1)[1].split(
        'unsigned int dluma_lua_discover_locals(', 1
    )[0]
    assert 'dluma_mod_package_discover' not in preflight
    assert 'dluma_mod_manifest_parse' in preflight
    assert 'DLUMA_MOD_MANIFEST_MAX_BYTES' in preflight
    assert 'bytes_left = 1024U * 1024U' in preflight
    assert 'manifests_left = 64U' in preflight
    assert 'manifest.scope == DLUMA_SCOPE_MAP && map_name' in preflight
    assert 'dluma_stricmp(manifest.map, map_name) == 0' in preflight
    assert 'manifest.scope == DLUMA_SCOPE_MAP && !map_name' in preflight
