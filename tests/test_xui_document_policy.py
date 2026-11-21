"""Exercise the actual document activation policy separately from native calls."""
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[1]


def test_ordinary_document_policy_is_player_only(tmp_path):
    text = (ROOT/'src/fixes/custom_map_asset_isolation/NativeXuiDocumentIntegration.inl').read_text()
    body = text[text.index('bool NativeDocumentEnabled()'):text.index('bool NativeXuiObservationRequested()')]
    source = tmp_path/'policy.cpp'
    source.write_text('#include <cassert>\n#include "dlw_dual_host_runtime.h"\n'
                      'static DlumaHostKind test_host=DLUMA_HOST_UNKNOWN;\n'
                      'extern "C" DlumaHostKind dluma_dual_host_runtime_kind(void){return test_host;}\n'
                      +body+'\nint main(){assert(!NativeDocumentEnabled());'
                      'test_host=DLUMA_HOST_CHROME_EDITOR;assert(!NativeDocumentEnabled());'
                      'test_host=DLUMA_HOST_PLAYER_STANDALONE;assert(NativeDocumentEnabled());'
                      'test_host=DLUMA_HOST_PLAYER_EDITOR_PLAYTEST;assert(NativeDocumentEnabled());}\n')
    script = tmp_path/'build.cmd'
    exe = tmp_path/'policy.exe'
    script.write_text('@echo off\ncall tools\\setup_msvc.bat\nif errorlevel 1 exit /b 1\n'
                      f'cl.exe /nologo /TP /MT /W4 /WX /I"{ROOT / "src"}" "{source}" '
                      f'/Fo"{tmp_path / "policy.obj"}" /Fe"{exe}"\nif errorlevel 1 exit /b 1\n'
                      f'"{exe}"\nexit /b %errorlevel%\n')
    result = subprocess.run(['cmd.exe','/d','/c',str(script)],cwd=ROOT,capture_output=True,text=True,timeout=90)
    assert result.returncode == 0, result.stdout+result.stderr


def test_ordinary_observation_retains_exact_hash_and_route_checks():
    text=(ROOT/'src/fixes/custom_map_asset_isolation/CustomMapAssetIsolationFix.cpp').read_text()
    body=text[text.index('FixStatus InitializeXuiObservationOnly('):text.index('FixStatus Initialize(const RuntimeContext&')]
    for check in ('SupportedIdentity(context)',
                  'ValidateLoadedModuleSha256(context.engine_module,kSupportedEngineSha256)',
                  'ValidateLoadedModuleSha256(context.gamedll_module,kSupportedGamedllSha256)',
                  'ValidateLoadedModuleSha256(context.filesystem_module,kSupportedFilesystemSha256)',
                  'ValidateAtomicRouteMutationSafety()', 'PinLoaderIfNeeded(false)'):
        assert check in body and body.index(check)<body.index('InstallMandatoryRoutes()')
