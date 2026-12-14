"""Format fixtures for the native companion CSB inventory and sensor cue route."""
import hashlib
import json
import os
from pathlib import Path
import struct
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory
import unittest

from tools import check_music_cue as cue


def csb(*names):
    """Build CSB metadata carrying only small fixture FSB5 blocks, not decoded audio."""
    payload = bytearray(72)
    struct.pack_into("<4s6I", payload, 0, b"FSB5", 1, 1, 8, 0, 4, 0)
    bank = bytearray(76 + 88 * len(names))
    struct.pack_into("<III", bank, 64, 76, len(names), 0x08000008)
    for index, name in enumerate(names):
        row = 76 + 88 * index
        name = name.encode("ascii")
        bank[row:row + len(name)] = name
        struct.pack_into("<5I", bank, row + 64, len(bank), len(payload), 0, 72000 + index, 1500 + index)
        bank.extend(payload)
    return bytes(bank)


class SensorMusicCueTests(unittest.TestCase):
    def setUp(self):
        tmp = TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.directory = Path(tmp.name)

    def bank(self, name, *cues):
        path = self.directory / name
        path.write_bytes(csb(*cues))
        return path

    def inspect(self, request, *paths):
        return cue.inspect_sensor_cues(paths, [request])["cues"][0]

    def test_exact_name_precedes_optional_ogg_fallback(self):
        bank = self.bank("first.csb", "main.ogg", "main")
        result = self.inspect("main.ogg", bank)
        self.assertEqual((result["status"], result["lookup"], result["candidates"][0]["cue"]),
                         ("unique_file_candidate", "authored", "main.ogg"))

    def test_stock_fixture_uses_only_final_ogg_suffix_fallback(self):
        bank = self.bank("music.csb", "intro", "main", "end")
        result = self.inspect("main.OGG", bank)
        self.assertEqual(result["probes"], ["main.OGG", "main"])
        self.assertEqual((result["status"], result["lookup"], result["candidates"][0]["duration_ms"]),
                         ("unique_file_candidate", "without_ogg", 1501))
        self.assertEqual(self.inspect("main.wav", bank)["status"], "absent_in_supplied_banks")
        self.assertEqual(self.inspect("main.ogg.bak", bank)["status"], "absent_in_supplied_banks")

    def test_identical_or_case_colliding_cues_across_banks_stay_ambiguous(self):
        first = self.bank("first.csb", "main")
        other = self.bank("second.csb", "Main")
        result = self.inspect("main.ogg", first, other)
        self.assertEqual((result["status"], len(result["candidates"])),
                         ("ambiguous_in_supplied_banks", 2))
        self.assertEqual(self.inspect("MAIN", first)["status"], "case_mismatch")

    def test_missing_cue_is_not_derived_from_unrecognized_bank(self):
        bank = self.bank("broken.csb", "main")
        bank.write_bytes(bank.read_bytes()[:23])
        with self.assertRaisesRegex(cue.CueCheckError, "bank .*not verifiable"):
            self.inspect("main", bank)

    def test_corrupt_or_unknown_bank_layouts_are_not_read_as_cue_inventory(self):
        bank = self.directory / "unsupported.csb"
        for offset, value in ((72, 0), (68, 65), (76 + 64, 0),
                              (76 + 80, 0), (76 + 88 + 12, 0)):
            with self.subTest(offset=offset):
                blob = bytearray(csb("main"))
                struct.pack_into("<I", blob, offset, value)
                bank.write_bytes(blob)
                with self.assertRaises(cue.CueCheckError):
                    self.inspect("main", bank)
        bank.write_bytes(csb("main", "Main"))
        with self.assertRaisesRegex(cue.CueCheckError, "duplicate cue"):
            self.inspect("main", bank)

    def test_cli_emits_bank_identity_and_known_route_without_touching_files(self):
        bank = self.bank("music.csb", "main")
        before = bank.read_bytes()
        launch = [sys.executable, cue.__file__, "--bank", str(bank), "--cue", "main.ogg"]
        run = subprocess.run(launch, capture_output=True, text=True)
        self.assertEqual(run.returncode, 0, run.stderr)
        data = json.loads(run.stdout)
        self.assertEqual(data["route"]["bus"], "music")
        self.assertEqual(data["route"]["submission"], "PlayWave2D")
        self.assertIsNone(data["route"]["available_in_player"])
        self.assertEqual(data["banks"][0]["sha256"], hashlib.sha256(before).hexdigest())
        self.assertEqual(bank.read_bytes(), before)
        invalid = subprocess.run(launch + ["--route", "positional"], capture_output=True, text=True)
        self.assertEqual(invalid.returncode, 2)
        self.assertIn("fixed music bus", invalid.stderr)
        absent = subprocess.run(launch + ["--cue", "missing.ogg"], capture_output=True, text=True)
        self.assertEqual(absent.returncode, 1)
        self.assertEqual(json.loads(absent.stdout)["cues"][-1]["status"], "absent_in_supplied_banks")

    def test_invalid_cue_and_repeated_bank_input_are_explicit_errors(self):
        bank = self.bank("music.csb", "main")
        with self.assertRaisesRegex(cue.CueCheckError, "cue name"):
            self.inspect("../main.ogg", bank)
        with self.assertRaisesRegex(cue.CueCheckError, "repeated bank"):
            self.inspect("main", bank, bank)


def source_block(path, start, end):
    body = path.read_text(encoding="utf-8")
    left = body.index(start)
    return body[left:body.index(end, left)]


@unittest.skipUnless(shutil.which(os.environ.get("CC", "cc")), "portable C compiler not available")
class CompiledRouteParityTests(unittest.TestCase):
    def test_offline_inventory_and_probe_order_match_compiled_native_source(self):
        root = Path(__file__).resolve().parents[1]
        archive = root / "src/dlw_companion_archive.c"
        sensor = root / "src/game/dlw_music_sensor.c"
        inventory = source_block(archive, "static int dluma_native_companion_csb_name_valid(",
                                 "int dluma_companion_archive_catalog_locked_bank(")
        probe = source_block(sensor, "static int prepare_track(", "static int start_sensor(")
        route = source_block(sensor, "static int sensor_play(", "static int sensor_wave_state(")
        self.assertIn("request.route = DLUMA_MEDIA_ROUTE_MUSIC;", route)
        self.assertIn("dluma_player_media_adapter_play_music_preset_cue(", route)
        media = source_block(root / "src/dlw_player_media_adapter.c",
                             "static int dluma_player_media_play(",
                             "int dluma_player_media_adapter_play(")
        self.assertIn("request->route != DLUMA_MEDIA_ROUTE_MUSIC", media)
        self.assertIn("profile->play_wave_2d(", media)
        header = r"""#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "dlw_music_scr.h"

#define DLUMA_COMPANION_ARCHIVE_MAX_CUES 64U
typedef uint32_t DWORD;
typedef unsigned char BYTE;
typedef FILE* HANDLE;
typedef struct { DWORD size, data_offset; } DlumaCompanionArchiveEntry;
typedef struct { char name[128]; DWORD duration_ms; } FixtureCue;
typedef struct { FixtureCue cues[64]; DWORD cue_count; } DlumaCompanionArchiveAudioManifest;

static DWORD dluma_native_companion_u32(const BYTE* p) {
    return (DWORD)p[0] | ((DWORD)p[1] << 8) | ((DWORD)p[2] << 16) | ((DWORD)p[3] << 24);
}
static int dluma_native_companion_add_u32(DWORD a, DWORD b, DWORD* out) {
    if (b > UINT32_MAX - a) return 0;
    *out = a + b; return 1;
}
static int dluma_native_companion_read_at(HANDLE f, DWORD off, void* out, DWORD n) {
    return !fseek(f, (long)off, SEEK_SET) && fread(out, 1, n, f) == n;
}
static int dluma_native_companion_bytes_equal(const char* a, const char* b, size_t n) {
    return !memcmp(a, b, n);
}
static int dluma_stricmp(const char* a, const char* b) {
    while (*a && tolower((unsigned char)*a) == tolower((unsigned char)*b)) { ++a; ++b; }
    return tolower((unsigned char)*a) - tolower((unsigned char)*b);
}
static void dluma_str_copy(char* out, size_t cap, const char* in) {
    size_t n = strlen(in) + 1;
    if (n > cap) abort();
    memcpy(out, in, n);
}
#define DLUMA_ARRAY_COUNT(x) (sizeof(x) / sizeof((x)[0]))

static const char* available;
static unsigned int attempts;
#define DLUMA_MEDIA_RESULT_SUCCESS 1
static int dluma_player_media_adapter_probe_music_preset_cue(
    void* manager, const char* cue, uint64_t* duration) {
    if (!manager) return 0;
    ++attempts;
    *duration = 1500;
    return !strcmp(cue, available);
}
"""
        checks = r"""
int main(int argc, char** argv) {
    if (argc == 3) {
        DlumaMusicScrTrack track = {0};
        track.playback.asset = 1;
        dluma_str_copy(track.cue, sizeof(track.cue), argv[1]);
        available = argv[2];
        int ok = prepare_track(&track, &track);
        printf("%u:%s\n", attempts, ok ? track.cue : "missing");
        return 0;
    }
    if (argc != 2) return 2;
    HANDLE f = fopen(argv[1], "rb");
    if (!f || fseek(f, 0, SEEK_END)) return 2;
    DlumaCompanionArchiveEntry e = {(DWORD)ftell(f), 0};
    DlumaCompanionArchiveAudioManifest manifest = {0};
    DWORD count = 0;
    if (dluma_native_companion_validate_csb_inventory(f, &e, &count, &manifest)) {
        for (DWORD i = 0; i < count; ++i)
            printf("%s:%u\n", manifest.cues[i].name, manifest.cues[i].duration_ms);
    } else {
        puts("unverifiable");
    }
    return fclose(f);
}
"""
        with TemporaryDirectory() as temp:
            directory = Path(temp)
            source = directory / "adapter.c"
            exe = directory / ("adapter.exe" if os.name == "nt" else "adapter")
            source.write_text(header + inventory + probe + checks, encoding="utf-8")
            subprocess.run([os.environ.get("CC", "cc"), "-std=c11", "-O2", "-Wall",
                            "-Wextra", "-Werror", "-I", str(root / "src/game"), str(source),
                            "-o", str(exe)], check=True)
            def native(*args):
                return subprocess.check_output([str(exe), *map(str, args)], text=True).strip()

            path = directory / "fixture.csb"
            path.write_bytes(csb("intro", "main", "end"))
            self.assertEqual(native(path), "intro:1500\nmain:1501\nend:1502")
            result = cue.inspect_sensor_cues([path], ["main.ogg"])["cues"][0]
            self.assertEqual(result["candidates"][0]["duration_ms"], 1501)
            self.assertEqual(native("main.ogg", "main.ogg"), "1:main.ogg")
            self.assertEqual(native("main.OGG", "main"), "2:main")
            self.assertEqual(native("main.wav", "main"), "1:missing")
            self.assertEqual(native("main.ogg.bak", "main"), "1:missing")
            self.assertEqual(native("main.ogg", "somewhere_else"), "2:missing")

            broken = [csb("duplicate", "DUPLICATE"), csb("main")[:-1], b"foreign" * 100]
            for blob in broken:
                path.write_bytes(blob)
                self.assertEqual(native(path), "unverifiable")
                with self.assertRaises(cue.CueCheckError):
                    cue.inspect_sensor_cues([path], ["main"])
