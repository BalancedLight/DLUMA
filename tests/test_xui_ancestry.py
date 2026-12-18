from pathlib import Path
import subprocess


ROOT = Path(__file__).resolve().parents[1]


def test_full_ancestry_distinguishes_branches_but_rejects_duplicate_siblings(tmp_path):
    backend = (ROOT / 'src/game/dlw_hud_visibility_backend.c').read_text()
    resolver = backend.split('static int resolve(', 1)[1].split('\nint dluma_hud_visibility_backend_validate', 1)[0]
    harness = r'''
#include <assert.h>
#include <string.h>
typedef struct HudNode {
    int *element, *root;
    const char *screen, *path, *id;
} HudNode;
typedef struct DlumaHudVisibilityRule { const char *screen,*target; } DlumaHudVisibilityRule;
static struct { HudNode nodes[8]; unsigned node_count; } g_hud;
#define dluma_stricmp _stricmp
#define dluma_strcmp strcmp
static int scan_screen(const char* screen) { return !strcmp(screen,"HUD.xui"); }
/* Rooted traversal is covered by hud_tree_backend_fake_harness.c. This
 * fixture exercises the separate non-rooted ancestry resolver. */
static int resolve_from_root(const char* screen, const char* path, HudNode** found)
{ (void)screen; (void)path; (void)found; return 0; }
'''
    main = r'''
int main(void) {
    HudNode* found = NULL;
    DlumaHudVisibilityRule rule = {"HUD.xui", "Left/I_Image"};
    const HudNode fixtures[] = {
        {NULL,NULL,"HUD.xui","Left","Left"}, {NULL,NULL,"HUD.xui","Right","Right"},
        {NULL,NULL,"HUD.xui","Left/I_Image","I_Image"}, {NULL,NULL,"HUD.xui","Right/I_Image","I_Image"},
        {NULL,NULL,"HUD.xui","Left","Left"}, {NULL,NULL,"HUD.xui","Right/I_Image","I_Image"},
    };
    memcpy(g_hud.nodes,fixtures,sizeof(fixtures)); g_hud.node_count=4;
    assert(resolve(&rule,&found)==1 && found==&g_hud.nodes[2]);
    rule.target="Right/I_Image"; assert(resolve(&rule,&found)==1 && found==&g_hud.nodes[3]);
    rule.target="I_Image"; assert(resolve(&rule,&found)==-1);
    rule.target="Left/NotPresent"; assert(resolve(&rule,&found)==0);
    g_hud.node_count=5;
    rule.target="Left/I_Image"; assert(resolve(&rule,&found)==-1);
    g_hud.node_count=6;
    rule.target="Right/I_Image"; assert(resolve(&rule,&found)==-1);
}
'''
    (tmp_path / 'ancestry.c').write_text(harness + 'static int resolve(' + resolver + main)
    script = tmp_path / 'build.cmd'
    script.write_text('@echo off\n'
                      f'call "{ROOT / "tools/setup_msvc.bat"}" || exit /b 1\n'
                      'cl.exe /nologo /TC /W4 /WX /Feancestry.exe ancestry.c || exit /b 1\n'
                      'ancestry.exe\nexit /b %errorlevel%\n')
    result = subprocess.run(['cmd.exe', '/d', '/c', str(script)], cwd=tmp_path,
                            capture_output=True, text=True, timeout=90)
    assert result.returncode == 0, result.stdout + result.stderr
