#include "../src/game/dlw_chapter_writer.h"
#include "../src/game/dlw_chapter_context.h"
#include "../src/dlw_quest_phase_runtime.h"
#include "../src/dlw_project_owner_identity.h"
#include <stdio.h>
#include <string.h>
__declspec(dllimport) BOOL WINAPI SetEnvironmentVariableW(LPCWSTR, LPCWSTR);

#define CHECK(x) do { if (!(x)) { printf("FAIL line %d\n", __LINE__); return 1; } } while (0)
static WCHAR local_root[DLUMA_MAX_WPATH], project_root[DLUMA_MAX_WPATH], xml_path[DLUMA_MAX_WPATH];
static WCHAR source_path[DLUMA_MAX_WPATH], sidecar_path[DLUMA_MAX_WPATH];
static volatile LONG store_errors;
static const char *args_a = "{\"checkpoint\":\"StageA\",\"chapter\":\"A\"}";
static const char *args_b = "{\"checkpoint\":\"StageB\",\"chapter\":\"B\"}";

void *dluma_alloc(SIZE_T n) { return HeapAlloc(GetProcessHeap(), 0, n); }
void dluma_free(void *p) { if (p) HeapFree(GetProcessHeap(), 0, p); }
void dluma_log_pair(const char *a,const char *b,const char *c)
{ (void)a; if (!strcmp(b,"chapter_save") && !strcmp(c,"store_error")) dluma_atomic_increment(&store_errors); }
int dluma_wstricmp(const WCHAR *a,const WCHAR *b) { return _wcsicmp(a,b); }
int dluma_stricmp(const char *a,const char *b) { return _stricmp(a,b); }
void dluma_str_copy(char *d,unsigned c,const char *s) { if (c) { strncpy(d,s,c-1); d[c-1]=0; } }
void dluma_str_append(char *d,unsigned c,const char *s) { size_t n=strlen(d); if(n<c) dluma_str_copy(d+n,c-(unsigned)n,s); }
void dluma_wstr_copy(WCHAR *d,unsigned c,const WCHAR *s) { if (c) { wcsncpy(d,s,c-1); d[c-1]=0; } }
int dluma_utf8_to_wide(const char *s,WCHAR *d,unsigned c)
{ return MultiByteToWideChar(CP_UTF8,0,s,-1,d,(int)c)>0; }
int dluma_valid_map_segment(const char *s) { return !strcmp(s,"map"); }
int dluma_checked_path_join(WCHAR *out,unsigned capacity,const WCHAR *left,const WCHAR *right)
{
    WCHAR tmp[DLUMA_MAX_WPATH]; size_t n=wcslen(left), m=wcslen(right);
    if (n+m+2U>capacity) return 0;
    wcscpy(tmp,left); if (n && left[n-1]!=L'\\') wcscat(tmp,L"\\"); wcscat(tmp,right);
    wcscpy(out,tmp); return 1;
}
int dluma_final_path_equal_or_under(const WCHAR *path,const WCHAR *root)
{ size_t n=wcslen(root); return !_wcsnicmp(path,root,n) && (!path[n] || path[n]==L'\\'); }
int dluma_get_final_path_checked(HANDLE f,WCHAR *out,unsigned capacity)
{ DWORD n=GetFinalPathNameByHandleW(f,out,capacity,0); return n && n<capacity; }
int dluma_chapter_writer_test_local_root(WCHAR *out,unsigned int capacity)
{ dluma_wstr_copy(out,capacity,local_root); return 1; }
int dluma_chapter_context_prepare(const WCHAR *project,const char *map,unsigned generation,DlumaChapterContext *out)
{
    HANDLE dir; WCHAR final[DLUMA_MAX_WPATH];
    if (_wcsicmp(project,project_root) || strcmp(map,"map")) return 0;
    dir=CreateFileW(project,FILE_READ_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,0,
                    OPEN_EXISTING,FILE_FLAG_BACKUP_SEMANTICS,0);
    if (dir==INVALID_HANDLE_VALUE || !dluma_get_final_path_checked(dir,final,DLUMA_MAX_WPATH)) return 0;
    CloseHandle(dir); memset(out,0,sizeof(*out));
    memset(out->identity.project,'a',64); strcpy(out->identity.map,"map"); strcpy(out->identity.slot,"default");
    memset(out->identity.content_revision,0x52,32); out->generation=generation;
    dluma_wstr_copy(out->project_root,DLUMA_MAX_WPATH,final); out->stages.count=2;
    strcpy(out->stages.items[0].key,"StageA"); strcpy(out->stages.items[0].quest,"Quest");
    strcpy(out->stages.items[1].key,"StageB"); strcpy(out->stages.items[1].quest,"Quest"); return 1;
}
int dluma_chapter_context_prepare_held(const WCHAR *project,const char *map,unsigned generation,DlumaChapterContext *out,DlumaChapterProof *proof)
{ memset(proof,0,sizeof(*proof)); return dluma_chapter_context_prepare(project,map,generation,out); }
void dluma_chapter_context_release_proof(DlumaChapterProof *proof) { memset(proof,0,sizeof(*proof)); }
int dluma_quest_phase_load_project_bindings(const WCHAR *root,unsigned generation,DlumaQuestPhaseBindingSet *out)
{
    HANDLE f; WCHAR final[DLUMA_MAX_WPATH], source_final[DLUMA_MAX_WPATH], sidecar_final[DLUMA_MAX_WPATH];
    char hash[65], source_hash[65], sidecar_hash[65]; unsigned i;
    if (_wcsicmp(root,project_root)) return 0;
    f=CreateFileW(xml_path,GENERIC_READ,FILE_SHARE_READ,0,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,0);
    if (f==INVALID_HANDLE_VALUE || !dluma_get_final_path_checked(f,final,DLUMA_MAX_WPATH) ||
        !dluma_sha256_handle_hex(f,DLUMA_CHAPTER_MAX_XML_BYTES,hash)) return 0;
    CloseHandle(f);
    f=CreateFileW(source_path,GENERIC_READ,FILE_SHARE_READ,0,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,0);
    if (f==INVALID_HANDLE_VALUE || !dluma_get_final_path_checked(f,source_final,DLUMA_MAX_WPATH) ||
        !dluma_sha256_handle_hex(f,DLUMA_CHAPTER_MAX_XML_BYTES,source_hash)) return 0;
    CloseHandle(f);
    f=CreateFileW(sidecar_path,GENERIC_READ,FILE_SHARE_READ,0,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,0);
    if (f==INVALID_HANDLE_VALUE || !dluma_get_final_path_checked(f,sidecar_final,DLUMA_MAX_WPATH) ||
        !dluma_sha256_handle_hex(f,DLUMA_CHAPTER_MAX_XML_BYTES,sidecar_hash)) return 0;
    CloseHandle(f); memset(out,0,sizeof(*out));
    for (i=0;i<64U;++i) {
        if (hash[i]>='a' && hash[i]<='f') hash[i]=(char)(hash[i]-'a'+'A');
        if (source_hash[i]>='a' && source_hash[i]<='f') source_hash[i]=(char)(source_hash[i]-'a'+'A');
        if (sidecar_hash[i]>='a' && sidecar_hash[i]<='f') sidecar_hash[i]=(char)(sidecar_hash[i]-'a'+'A');
    }
    out->bindings=(DlumaQuestPhaseBindingSnapshot*)dluma_alloc(2U*sizeof(*out->bindings));
    if (!out->bindings) return 0; memset(out->bindings,0,2U*sizeof(*out->bindings));
    out->map_generation=generation; out->binding_count=2;
    for (i=0;i<2;++i) {
        DlumaQuestPhaseBindingSnapshot *b=&out->bindings[i]; const char *args=i?args_b:args_a;
        strcpy(b->quest_id,"Quest"); strcpy(b->phase_id,i?"PhaseB":"PhaseA");
        strcpy(b->provider_mod,"dluma.chapters"); strcpy(b->handler_id,"save"); memset(b->binding_hash,'b',64);
        strcpy(b->arguments,args); b->arguments_size=(unsigned)strlen(args);
        dluma_wstr_copy(b->output_path,DLUMA_MAX_WPATH,final); strcpy(b->output_sha256,hash);
        dluma_wstr_copy(b->source_path,DLUMA_MAX_WPATH,source_final); strcpy(b->source_sha256,source_hash);
        dluma_wstr_copy(b->sidecar_path,DLUMA_MAX_WPATH,sidecar_final); strcpy(b->sidecar_sha256,sidecar_hash);
    }
    return 1;
}
void dluma_quest_phase_release_bindings(DlumaQuestPhaseBindingSet *b)
{ dluma_free(b->bindings); memset(b,0,sizeof(*b)); }

static void set_event(DlumaChapterWriteEvent *e,const char *phase,const char *args)
{
    memset(e,0,sizeof(*e)); dluma_wstr_copy(e->project_root,DLUMA_MAX_WPATH,project_root);
    strcpy(e->map,"map"); e->generation=1; strcpy(e->quest_id,"Quest"); strcpy(e->phase_id,phase);
    memset(e->binding_hash,'b',64); strcpy(e->arguments,args); e->arguments_size=(unsigned)strlen(args);
}

int wmain(int argc,wchar_t **argv)
{
    DlumaChapterWriteEvent e; DlumaCheckpointIdentity identity; DlumaCheckpointRecord out;
    WCHAR path[DLUMA_MAX_WPATH], part[DLUMA_MAX_WPATH], project_hash[65]; unsigned int i;
    int profile_mode;
    CHECK(argc==3 || argc==4); dluma_wstr_copy(local_root,DLUMA_MAX_WPATH,argv[1]);
    profile_mode = argc==4 && !wcscmp(argv[3], L"profile");
    dluma_wstr_copy(project_root,DLUMA_MAX_WPATH,argv[2]);
    CHECK(dluma_checked_path_join(part,DLUMA_MAX_WPATH,project_root,L"data\\quests\\map"));
    CHECK(dluma_checked_path_join(xml_path,DLUMA_MAX_WPATH,part,L"sample_quest.xml"));
    CHECK(dluma_checked_path_join(source_path,DLUMA_MAX_WPATH,part,L"sample.pxsl"));
    CHECK(dluma_checked_path_join(sidecar_path,DLUMA_MAX_WPATH,part,L"sample.dlumaq.json"));
    set_event(&e,"PhaseA",args_a); CHECK(!dluma_chapter_writer_submit(&e));
    if (argc==4 && !wcscmp(argv[3], L"invalid")) {
        CHECK(!dluma_chapter_writer_start()); puts("PASS: invalid profile rejected"); return 0;
    }
    CHECK(dluma_chapter_writer_start()); CHECK(dluma_chapter_writer_start());
    CHECK(SetEnvironmentVariableW(L"DLUMA_CHAPTER_PROFILE", L"changed_after_start"));
    dluma_chapter_writer_set_generation(1);
    CHECK(dluma_chapter_writer_submit(&e));
    if (argc==4 && !wcscmp(argv[3], L"blocked")) {
        CHECK(dluma_chapter_writer_stop());
        CHECK(dluma_atomic_compare_exchange(&store_errors,0,0)==1);
        puts("PASS: unsafe directory rejected"); return 0;
    }
    set_event(&e,"PhaseB",args_b); CHECK(dluma_chapter_writer_submit(&e));
    set_event(&e,"PhaseA",args_a); CHECK(dluma_chapter_writer_submit(&e));
    set_event(&e,"PhaseA",args_a); e.binding_hash[0]='x'; CHECK(dluma_chapter_writer_submit(&e));
    CHECK(dluma_chapter_writer_stop());
    for (i=0;i<64U;++i) project_hash[i]=L'a'; project_hash[64]=0;
    CHECK(dluma_checked_path_join(path,DLUMA_MAX_WPATH,local_root,L"DLUMA\\CustomMapSaves"));
    CHECK(dluma_checked_path_join(part,DLUMA_MAX_WPATH,path,project_hash));
    CHECK(dluma_checked_path_join(path,DLUMA_MAX_WPATH,part,
        profile_mode ? L"map\\p-alt.slot_2.dlcp" : L"map\\default.dlcp"));
    memset(&identity,0,sizeof(identity)); memset(identity.project,'a',64);
    strcpy(identity.map,"map"); strcpy(identity.slot,profile_mode ? "p-alt.slot_2" : "default");
    memset(identity.content_revision,0x52,32);
    CHECK(dluma_checkpoint_load(path,&identity,&out)==DLUMA_CHECKPOINT_OK);
    CHECK(out.revision==2 && !strcmp(out.checkpoint,"StageB"));
    CHECK(dluma_chapter_writer_start()); dluma_chapter_writer_set_generation(2);
    set_event(&e,"PhaseA",args_a); CHECK(!dluma_chapter_writer_submit(&e));
    CHECK(dluma_chapter_writer_stop());
    CHECK(dluma_checkpoint_load(path,&identity,&out)==DLUMA_CHECKPOINT_OK && out.revision==2);
    puts("PASS: chapter writer"); return 0;
}
