from pathlib import Path
import subprocess


ROOT = Path(__file__).resolve().parents[1]


def test_full_ancestry_distinguishes_branches_but_rejects_duplicate_siblings(tmp_path):
    backend = (ROOT / 'src/game/dlw_hud_visibility_backend.c').read_text()
    resolver = backend.split('static int resolve_from_root(', 1)[1].split('\nint dluma_hud_visibility_backend_validate', 1)[0]
    harness = r'''
#include <assert.h>
#include <string.h>
typedef struct HudNode {
    int *element, *root;
    const char *screen, *path, *id;
    void *parent;
} HudNode;
typedef struct DlumaHudVisibilityRule { const char *screen,*target; } DlumaHudVisibilityRule;
static struct { HudNode nodes[8]; unsigned node_count; } g_hud;
#define dluma_stricmp _stricmp
#define dluma_strcmp strcmp
static int scan_screen(const char* screen) { return !strcmp(screen,"HUD.xui"); }
'''
    main = r'''
int main(void) {
    HudNode* found = NULL;
    DlumaHudVisibilityRule rule = {"HUD.xui", "Left/I_Image"};
    const HudNode fixtures[] = {
        {NULL,NULL,"HUD.xui","Left","Left",NULL}, {NULL,NULL,"HUD.xui","Right","Right",NULL},
        {NULL,NULL,"HUD.xui","Left/I_Image","I_Image",NULL}, {NULL,NULL,"HUD.xui","Right/I_Image","I_Image",NULL},
        {NULL,NULL,"HUD.xui","Left","Left",NULL}, {NULL,NULL,"HUD.xui","Right/I_Image","I_Image",NULL},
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
    int ids[7] = {0};
    g_hud.nodes[6] = (HudNode){&ids[6], &ids[6], "HUD.xui", "", "", NULL};
    for (unsigned i = 0; i < 6; ++i) {
        g_hud.nodes[i].element = &ids[i];
        g_hud.nodes[i].root = &ids[6];
        g_hud.nodes[i].parent = i == 2 ? &ids[0] :
            (i == 3 || i == 5) ? &ids[1] : &ids[6];
    }
    g_hud.nodes[4].screen = "Other.xui";
    g_hud.nodes[5].screen = "Other.xui";
    g_hud.node_count = 7;
    rule.target="/Left/I_Image"; assert(resolve(&rule,&found)==1 && found==&g_hud.nodes[2]);
    rule.target="/Right/I_Image"; assert(resolve(&rule,&found)==1 && found==&g_hud.nodes[3]);
    g_hud.nodes[5].screen = "HUD.xui";
    assert(resolve(&rule,&found)==-1);
}
'''
    (tmp_path / 'ancestry.c').write_text(harness + 'static int resolve_from_root(' + resolver + main)
    script = tmp_path / 'build.cmd'
    script.write_text('@echo off\n'
                      f'call "{ROOT / "tools/setup_msvc.bat"}" || exit /b 1\n'
                      'cl.exe /nologo /TC /W4 /WX /Feancestry.exe ancestry.c || exit /b 1\n'
                      'ancestry.exe\nexit /b %errorlevel%\n')
    result = subprocess.run(['cmd.exe', '/d', '/c', str(script)], cwd=tmp_path,
                            capture_output=True, text=True, timeout=90)
    assert result.returncode == 0, result.stdout + result.stderr
