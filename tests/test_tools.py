from __future__ import annotations

import importlib.util
import json
import os
import re
import subprocess
import sys
import zipfile
from pathlib import Path, PurePosixPath
import xml.etree.ElementTree as ET

import pytest

from tools import build_managed_runtime

ROOT = Path(__file__).resolve().parents[1]
LOADER_VERSION = re.search(
    r'^\s*#define\s+DLUMA_VERSION\s+"(\d+(?:\.\d+)+)"\s*$',
    (ROOT / "src" / "dlw_common.h").read_text(encoding="utf-8"),
    re.MULTILINE,
).group(1)
MOD_NAME = f"DLUMA ({LOADER_VERSION}).mod"


def load_module(name: str, path: Path):
    spec = importlib.util.spec_from_file_location(name, path)
    module = importlib.util.module_from_spec(spec)
    assert spec.loader
    sys.modules[name] = module
    spec.loader.exec_module(module)
    return module


validator = load_module("validate_dlscript", ROOT / "tools" / "validate_dlscript.py")
peverify = load_module("verify_pe", ROOT / "tools" / "verify_pe.py")


def test_build_deploy_and_release_require_complete_packages():
    project = ET.parse(ROOT / "DLUMA.vcxproj")
    namespace = {"m": "http://schemas.microsoft.com/developer/msbuild/2003"}
    copies = [item for item in project.findall(".//m:Copy", namespace)
              if "assets\\editor-splash\\startup.gif" in item.get("SourceFiles", "")]
    assert len(copies) == 1
    assert "Condition" not in copies[0].attrib
    verifiers = [item.get("Command", "") for item in project.findall(".//m:Exec", namespace)
                 if "verify_package_manifest.py" in item.get("Command", "")]
    assert verifiers and all("--require-complete" in command for command in verifiers)
    assert '"--require-complete"' in (ROOT / "tools/prepare_release.py").read_text(encoding="utf-8")


def test_editor_startup_artwork_survives_source_archive(tmp_path):
    relative = "assets/editor-splash/startup.gif"
    archive = tmp_path / "splash-source.zip"
    result = subprocess.run(["git", "archive", "--format=zip", "--output", str(archive),
                             "HEAD", relative], cwd=ROOT, capture_output=True, text=True)
    assert result.returncode == 0, result.stderr
    with zipfile.ZipFile(archive) as source:
        assert source.read(relative) == (ROOT / relative).read_bytes()


def test_invalid_script_is_rejected():
    result = validator.validate_text("dlscript 1\non map_load\nunknown\n")
    assert not result.valid


def test_prebuilt_mod_exports_and_imports():
    result = peverify.inspect(ROOT / "bin" / "x64" / "Release" / MOD_NAME)
    assert result["machine"] == "0x8664"
    assert result["is_dll"]
    assert {"InitializeGameScriptDLL", "ShutdownGameScriptDLL", "DLUMA_GetVersion"}.issubset(result["exports"])
    assert {name.lower() for name in result["imports"]} <= {
        "kernel32.dll", "user32.dll", "gdi32.dll", "winhttp.dll", "bcrypt.dll", "advapi32.dll"
    }
    assert result["dynamic_base"]
    assert result["nx_compatible"]
    assert result["high_entropy_va"]
    assert result["control_flow_guard"]
    assert result["security_cookie"] != "0x0000000000000000"
    imported = {name for names in result["imported_functions"].values() for name in names}
    assert "InterlockedExchange" not in imported
    assert "InterlockedCompareExchange" not in imported


def test_prebuilt_lua_helper_exports_and_imports():
    helper = (
        ROOT
        / "build"
        / "package"
        / "Release"
        / "dluma_lua54.dll"
    )
    assert helper.is_file()
    result = peverify.inspect(helper)
    assert result["machine"] == "0x8664"
    assert result["is_dll"]
    assert "DLUMA_Lua54_GetApi" in result["exports"]
    assert set(result["imports"]) <= {"KERNEL32.dll"}
    imported = {
        name
        for names in result["imported_functions"].values()
        for name in names
    }
    assert "InterlockedExchange" not in imported
    assert "InterlockedCompareExchange" not in imported


def test_engine_source_has_no_build_specific_game_global_rva():
    source = (ROOT / "src" / "dlw_engine.c").read_text(encoding="utf-8")
    assert "0xACA818" not in source
    assert "0x16800" not in source
    assert 'GetProcAddress(state->engine_module, "CreateGame")' in source


def test_release_package_loader_matches_the_release_build():
    package = (ROOT / "build" / "package" / "Release" / MOD_NAME).read_bytes()
    release = (ROOT / "bin" / "x64" / "Release" / MOD_NAME).read_bytes()
    assert package == release


def test_installed_artifact_hash_matches_build_output():
    """Opt-in post-install identity gate used by the release workflow."""
    installed_path = os.environ.get("DLUMA_INSTALLED_MOD_PATH")
    if not installed_path:
        return
    release = ROOT / "bin" / "x64" / "Release" / MOD_NAME
    installed = Path(installed_path)
    assert installed.is_file()
    assert release.read_bytes() == installed.read_bytes()


def test_visual_studio_build_creates_clean_non_live_package():
    project_path = ROOT / "DLUMA.vcxproj"
    project_text = project_path.read_text(encoding="utf-8")
    project = ET.fromstring(project_text)
    namespace = {"msbuild": "http://schemas.microsoft.com/developer/msbuild/2003"}
    target = project.find("msbuild:Target[@Name='PackageWorkshop']", namespace)

    assert target is not None
    assert target.attrib["AfterTargets"] == "Build"
    assert "'$(DesignTimeBuild)' != 'true'" in target.attrib["Condition"]
    assert "'$(Configuration)' == 'Release'" not in target.attrib["Condition"]
    assert target.find("msbuild:Exec", namespace).get("Command") == "$(DlumaDirectoryCheck) --mode reset-staging"
    assert target.find("msbuild:Copy", namespace) is not None
    commands = [item.attrib["Command"] for item in target.findall("msbuild:Exec", namespace)]
    helper = next(command for command in commands if "build_lua54_helper_msvc.bat" in command)
    discord_helper = next(
        command
        for command in commands
        if "build_discord_presence_helper_msvc.bat" in command
    )
    command = next(command for command in commands if "build_content_pack.ps1" in command)
    assert "$(ProjectDir)tools\\build_lua54_helper_msvc.bat\" $(Configuration)" in helper
    assert "$(DlumaDiscordSdkRoot)" not in project_text
    assert "discord_partner_sdk" not in project_text
    assert (
        "$(ProjectDir)tools\\build_discord_presence_helper_msvc.bat\" "
        "$(Configuration) \"$(OutDir).\""
    ) in discord_helper
    assert "$(SystemRoot)\\System32\\WindowsPowerShell\\v1.0\\powershell.exe" in command
    assert "tools\\build_content_pack.ps1" in command
    assert "$(DlumaContentPackPath)" in command
    assert "verify_package_manifest.py" in project_text
    assert "DlumaSubscribedWorkshopModsDir" not in ET.tostring(
        target, encoding="unicode"
    )
    assert "DlumaDevToolsWorkshopModsDir" not in ET.tostring(
        target, encoding="unicode"
    )


def test_visual_studio_native_cleanup_is_explicit():
    project_path = ROOT / "DLUMA.vcxproj"
    project = ET.fromstring(project_path.read_text(encoding="utf-8"))
    namespace = {"msbuild": "http://schemas.microsoft.com/developer/msbuild/2003"}

    build_log = project.find(".//msbuild:BuildLog/msbuild:Path", namespace)
    prepare = project.find(
        "msbuild:Target[@Name='PrepareDlumaBuildDirectories']", namespace
    )

    assert build_log is not None
    assert build_log.text == (
        "$(ProjectDir)build\\logs\\$(Configuration)\\$(MSBuildProjectName).log"
    )
    assert prepare is not None
    assert project.find(".//msbuild:RemoveDir", namespace) is None
    assert prepare.find("msbuild:Exec", namespace).get("Command") == "$(DlumaDirectoryCheck) --mode validate"
    clean = project.find("msbuild:Target[@Name='CleanDlumaNativeDirectories']", namespace)
    assert "BeforeClean" in clean.get("BeforeTargets").split(";")
    assert clean.find("msbuild:Exec", namespace).get("Command") == "$(DlumaDirectoryCheck) --mode clean-native"


def test_visual_studio_project_includes_native_implementation_sources():
    project_path = ROOT / "DLUMA.vcxproj"
    project_text = project_path.read_text(encoding="utf-8")
    project = ET.fromstring(project_text)
    namespace = {"msbuild": "http://schemas.microsoft.com/developer/msbuild/2003"}
    sources = {
        item.attrib["Include"]
        for item in project.findall(".//msbuild:ClCompile", namespace)
        if "Include" in item.attrib
    }

    assert "src\\dlw_localization.c" in sources
    assert "src\\dlw_workshop_preview.c" in sources
    assert "<TreatWChar_tAsBuiltInType>false</TreatWChar_tAsBuiltInType>" in project_text
    assert "/Zc:wchar_t-" not in project_text
    assert (
        "<ModuleDefinitionFile>$(ProjectDir)build\\exports.def"
        "</ModuleDefinitionFile>"
    ) in project_text


def test_versioned_loader_deployment_removes_stale_siblings():
    project = ET.fromstring(
        (ROOT / "DLUMA.vcxproj").read_text(encoding="utf-8")
    )
    namespace = {"msbuild": "http://schemas.microsoft.com/developer/msbuild/2003"}
    deploy = project.find(
        "msbuild:Target[@Name='DeployLocalPackage']", namespace
    )

    assert deploy is not None
    helper = (ROOT / "tools" / "deploy_local_package.py").read_text(
        encoding="utf-8"
    )
    assert "--example-dir" not in helper
    assert "LOADER_MOD_PATTERN" in helper
    assert "_versioned_loader_mods(destination)" in helper
    assert "stale_mod.name.casefold() == mod_name.casefold()" in helper


def make_package(tmp_path: Path, omitted: str | None = None) -> Path:
    package = tmp_path / "package"
    package.mkdir()
    for name in (
        MOD_NAME,
        "LICENSE",
        "THIRD_PARTY_NOTICES.md",
        "dluma.pak",
        "dluma_lua54.dll",
        "LICENSE_LUA_5.4.8.txt",
        "dluma_discord_presence.dll",
        "dluma_nightly_updater.exe",
    ):
        (package / name).write_bytes(b"x")
    runtime_sources = []
    runtime_version = build_managed_runtime.RUNTIME_VERSION
    for index, relative in enumerate(
        (
            f"dotnet/host/fxr/{runtime_version}/hostfxr.dll",
            (
                "dotnet/shared/Microsoft.NETCore.App/"
                f"{runtime_version}/coreclr.dll"
            ),
            (
                "dotnet/shared/Microsoft.NETCore.App/"
                f"{runtime_version}/hostpolicy.dll"
            ),
            (
                "dotnet/shared/Microsoft.NETCore.App/"
                f"{runtime_version}/System.Private.CoreLib.dll"
            ),
            "dotnet/dotnet.exe",
            (
                "dotnet/shared/Microsoft.WindowsDesktop.App/"
                f"{runtime_version}/PresentationFramework.dll"
            ),
            "managed/Dluma.Managed.Bootstrap.dll",
            "managed/Dluma.Managed.Bootstrap.deps.json",
            "managed/Dluma.Managed.Bootstrap.runtimeconfig.json",
            "managed/Dluma.Managed.Sdk.dll",
            "diagnostics/loader_address_ranges.json",
            "updater/apply_nightly_update.ps1",
            "editor/startup.gif",
            "player/startup.png",
            "licenses/dotnet/LICENSE.txt",
            "licenses/dotnet/ThirdPartyNotices.txt",
            *(f"editor/{name}" for name in build_managed_runtime.EDITOR_THEME_ARTIFACTS),
            *(f"quest-graph/{name}" for name in build_managed_runtime.QUEST_GRAPH_ARTIFACTS),
            *(f"editor-wiki/{name}" for name in build_managed_runtime.EDITOR_WIKI_ARTIFACTS),
            *(f"editor-git/{name}" for name in build_managed_runtime.EDITOR_GIT_ARTIFACTS),
        )
    ):
        if omitted and (relative == omitted or relative.startswith(omitted + "/")):
            continue
        source = tmp_path / "runtime-source" / str(index)
        source.parent.mkdir(parents=True, exist_ok=True)
        source.write_bytes(relative.encode("utf-8"))
        runtime_sources.append(
            build_managed_runtime.SourceFile(
                source,
                PurePosixPath(relative),
            )
        )
    runtime_sources.sort(
        key=lambda item: item.destination.as_posix().casefold()
    )
    catalog_hash = (
        ROOT / "api" / "generated" / "dluma_api_catalog.sha256"
    ).read_text(encoding="ascii").strip()
    runtime_manifest = build_managed_runtime.build_manifest(
        runtime_sources,
        runtime_version,
        catalog_hash,
    )
    build_managed_runtime.write_runtime(
        package,
        runtime_sources,
        runtime_manifest,
    )
    return package


@pytest.mark.parametrize("omitted", [None, "editor-wiki", "editor-git",
                                     "editor/startup.gif", "player/startup.png"])
@pytest.mark.parametrize("entrypoint", ["verifier", "archive", "refresh", "workshop"])
def test_complete_package_policy(tmp_path: Path, omitted: str | None, entrypoint: str) -> None:
    package = make_package(tmp_path, omitted)
    output = tmp_path / "release"
    if entrypoint == "verifier":
        command = [sys.executable, str(ROOT / "tools/verify_package_manifest.py"),
                   "--package-dir", str(package), "--mod-name", MOD_NAME, "--require-complete"]
    else:
        command = [sys.executable, str(ROOT / "tools/prepare_release.py"),
                   "--package-dir", str(package), "--output-dir", str(output)]
        if entrypoint == "refresh":
            command.append("--refresh-workshop")
        elif entrypoint == "workshop":
            config = tmp_path / "workshop.json"
            config.write_text(json.dumps({}), encoding="utf-8")
            command.extend(["--workshop-config", str(config)])
    result = subprocess.run(command, capture_output=True, text=True, timeout=60)
    if omitted is None:
        assert result.returncode == 0, result.stderr
        if entrypoint in ("refresh", "workshop"):
            assert (output / "workshop/content/mods" / MOD_NAME).is_file()
        elif entrypoint == "archive":
            assert (output / f"DLUMA-{LOADER_VERSION}.zip").is_file()
    else:
        assert result.returncode != 0
        assert omitted in result.stderr
        assert not output.exists()


def test_package_manifest_rejects_extra_runtime_files(tmp_path):
    package = make_package(tmp_path)
    command = [
        sys.executable,
        str(ROOT / "tools" / "verify_package_manifest.py"),
        "--package-dir",
        str(package),
        "--mod-name",
        MOD_NAME,
    ]
    subprocess.run(command, check=True, capture_output=True, text=True)
    required = [*command, "--require-editor-splash"]
    subprocess.run(required, check=True, capture_output=True, text=True)
    splash = package / "dluma_runtime/editor/startup.gif"
    splash_bytes = splash.read_bytes()
    splash.write_bytes(b"modified")
    rejected_splash = subprocess.run(required, capture_output=True, text=True)
    assert rejected_splash.returncode != 0
    splash.write_bytes(splash_bytes)
    splash.unlink()
    manifest_path = package / "dluma_runtime/runtime-manifest.json"
    manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
    manifest["files"] = [record for record in manifest["files"] if record["path"] != "editor/startup.gif"]
    manifest_path.write_text(json.dumps(manifest), encoding="utf-8")
    subprocess.run(command, check=True, capture_output=True, text=True)
    missing_splash = subprocess.run(required, capture_output=True, text=True)
    assert missing_splash.returncode != 0
    assert "startup.gif" in missing_splash.stderr
    (package / "foreign.dll").write_bytes(b"x")
    rejected = subprocess.run(command, check=False, capture_output=True, text=True)
    assert rejected.returncode != 0
    assert "unexpected=['foreign.dll']" in rejected.stderr


def test_object_manifest_rejects_missing_and_foreign_objects(tmp_path):
    object_dir = tmp_path / "objects"
    object_dir.mkdir()
    (object_dir / "expected.obj").write_bytes(b"object")
    (object_dir / "foreign.obj").write_bytes(b"foreign")

    rejected = subprocess.run(
        [
            sys.executable,
            str(ROOT / "tools" / "verify_object_set.py"),
            "--object-dir",
            str(object_dir),
            "--expected",
            "expected.obj,missing.obj",
        ],
        check=False,
        capture_output=True,
        text=True,
    )

    assert rejected.returncode != 0
    output = rejected.stderr.lower()
    assert "missing.obj" in output
    assert "foreign.obj" in output


def test_ci_runs_geometry_and_rejects_tracked_visual_studio_state():
    workflow = (ROOT / ".github" / "workflows" / "windows-ci.yml").read_text(
        encoding="utf-8"
    )
    assert "--deselect" not in workflow
    assert "git ls-files -- \".vs\"" in workflow


def test_quest_graph_bridge_binds_pipe_peer_and_reports_saved_disk_path():
    source = (ROOT / "src" / "dlw_editor_quest_graph_bridge.c").read_text(
        encoding="utf-8"
    )

    assert "GetNamedPipeClientProcessId(pipe, &peer_process_id)" in source
    assert "peer_process_id == expected_process_id" in source
    assert "WaitForSingleObject(expected_process, 0) == WAIT_TIMEOUT" in source
    assert "dluma_qg_pipe_peer_is_companion(pipe)" in source
    assert "client_process_identity_refused" in source
    assert "diskPath\\\":null" not in source
    assert "dluma_qg_json_escape(output, capacity, &used, disk_path)" in source
    assert "slot->source_path, request->disk_path" in source


def test_quest_graph_bridge_initializes_runtime_lease_contract():
    source = (ROOT / "src" / "dlw_editor_quest_graph_bridge.c").read_text(
        encoding="utf-8"
    )

    assert "g_dluma_qg.runtime_lease.struct_size =" in source
    assert "(unsigned int)sizeof(g_dluma_qg.runtime_lease)" in source


def test_quest_graph_bridge_uses_executable_edit_validation_core():
    source = (ROOT / "src" / "dlw_editor_quest_graph_bridge.c").read_text(
        encoding="utf-8"
    )
    core = (ROOT / "src" / "core" / "dlw_quest_graph_edits.c").read_text(
        encoding="utf-8"
    )

    assert "dluma_quest_graph_edits_validate(" in source
    assert "dluma_quest_graph_json_string(" in source
    assert '"edit_payload_invalid"' in core
    assert '"edit_range_invalid"' in core
    assert '"edit_ordering_invalid"' in core
    assert '"edit_result_too_large"' in core


def test_quest_graph_button_uses_visible_stock_toolbar_slot():
    source = (ROOT / "src" / "dlw_editor_quest_graph_bridge.c").read_text(
        encoding="utf-8"
    )

    assert "#define DLUMA_QG_PATCH_DIFF_CONTROL 3601" in source
    assert "patch_rectangle.left -" in source
    assert "dialog_origin.x - width - 8" in source
    assert "patch_rectangle.top - dialog_origin.y" in source
    assert "dialog_origin.y + 8" not in source


def test_quest_graph_document_resolution_binds_owned_mounted_source():
    bridge = (ROOT / "src" / "dlw_editor_quest_graph_bridge.c").read_text(
        encoding="utf-8"
    )
    launch = (ROOT / "src" / "dlw_editor_launch.c").read_text(
        encoding="utf-8"
    )
    mounted = bridge[bridge.index("static int dluma_qg_mounted_source_path_core("):
                     bridge.index("static int dluma_qg_mounted_identity_matches(")]
    ownership = bridge[bridge.index("static int dluma_qg_project_from_native_source("):
                       bridge.index("int dluma_editor_quest_resolve_compile_paths(")]
    binding = bridge[bridge.index("static int dluma_qg_resolve_document("):
                     bridge.index("static int dluma_qg_json_append(")]

    assert "dluma_editor_launch_resolve_workshop_root(" in launch
    assert "g_dluma_qg.native_full_path(" in mounted
    assert 'dluma_qg_wide_ends_icase(wide, L".pxsl")' in mounted
    assert "dluma_qg_regular_file_path(wide, canonical, capacity)" in mounted
    assert "GetCurrentThreadId() == g_dluma_qg.owner_thread_id" in mounted
    assert "dluma_editor_launch_resolve_workshop_root(" in ownership
    assert "dluma_project_candidate_root_is_contained(" in ownership
    assert "dluma_final_path_equal_or_under(source_path, paths->quest_directory.final_path)" in ownership
    assert "dluma_project_regular_file_is_contained(paths->project.final_path, source_path)" in ownership
    assert "dluma_wstricmp(paths->canonical, source_path)" in ownership
    assert binding.index("dluma_qg_native_document(") < binding.index("dluma_qg_mounted_source_path(")
    assert binding.index("dluma_qg_mounted_source_path(") < binding.index("dluma_qg_project_from_native_source(")
    assert binding.index("dluma_qg_project_from_native_source(") < binding.index("slot->native_document = native_document")


def test_private_runtime_hash_admission_is_hex_case_insensitive():
    source = (ROOT / "src" / "core" / "dlw_runtime_tree.c").read_text(
        encoding="utf-8"
    )

    assert "static int dluma_runtime_sha256_equal(" in source
    assert "dluma_runtime_sha256_text(left)" in source
    assert "dluma_runtime_sha256_text(right)" in source
    assert "dluma_runtime_sha256_equal(" in source
    assert "actual_sha256, record->sha256" in source
