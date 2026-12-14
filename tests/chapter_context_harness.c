#include "../src/game/dlw_chapter_context.h"
#include "../src/dlw_project_owner_identity.h"
#include <stdio.h>
#include <string.h>
int dluma_classify_project_source(const WCHAR *path,DlumaProjectSourceDescription *out)
{
    DlumaDirectoryIdentity identity;
    if(!dluma_open_directory_identity(path,&identity))return 0;
    memset(out,0,sizeof(*out));dluma_wstr_copy(out->canonical_root,DLUMA_ARRAY_COUNT(out->canonical_root),identity.final_path);
    dluma_str_copy(out->source_identity,DLUMA_ARRAY_COUNT(out->source_identity),"local-project:aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa");return 1;
}
int wmain(int argc,WCHAR **argv)
{
    DlumaChapterContext *context;DlumaChapterProof proof;unsigned int i;WCHAR path[DLUMA_MAX_WPATH];HANDLE probe;
    if(argc!=2)return 2;context=(DlumaChapterContext*)dluma_alloc(sizeof(*context));if(!context)return 3;
    if(!dluma_chapter_context_prepare_held(argv[1],"fixture",7,context,&proof)){dluma_free(context);return 4;}
    if(proof.count!=3)return 5;
    if(!dluma_checked_path_join(path,DLUMA_ARRAY_COUNT(path),argv[1],L"data\\quests\\fixture\\fixture_invoke.scr"))return 6;
    probe=CreateFileW(path,GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,0,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,0);
    if(probe!=INVALID_HANDLE_VALUE){CloseHandle(probe);return 7;}
    dluma_chapter_context_release_proof(&proof);
    probe=CreateFileW(path,GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,0,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,0);
    if(probe==INVALID_HANDLE_VALUE)return 8;CloseHandle(probe);
    for(i=0;i<32;++i)printf("%02x",context->identity.content_revision[i]);
    printf(" %u %s\n",context->stages.count,context->stages.items[0].key);dluma_free(context);return 0;
}
