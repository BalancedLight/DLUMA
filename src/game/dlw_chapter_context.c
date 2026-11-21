#include "dlw_chapter_context.h"
#include "../dlw_project_owner_identity.h"
#include "../dlw_path_security.h"
#include <string.h>
#define CHAPTER_FILE_NAME 129U

typedef struct ChapterFile { WCHAR filename[CHAPTER_FILE_NAME];char lower[CHAPTER_FILE_NAME];char hash[65]; } ChapterFile;
static int chapter_map(const char *in,char *out,unsigned capacity)
{
    unsigned n=0;
    if (!in || !out || !capacity) return 0;
    while (*in) {
        unsigned char c=(unsigned char)*in++;
        if (c>='A' && c<='Z') c=(unsigned char)(c+('a'-'A'));
        if (!((c>='a'&&c<='z') || (c>='0'&&c<='9') || c=='_' || c=='-') || n+1U>=capacity) return 0;
        out[n++]=(char)c;
    }
    out[n]=0;
    return n!=0 && dluma_valid_map_segment(out);
}
static int chapter_directory(const WCHAR *path,const WCHAR *parent)
{
    DlumaDirectoryIdentity id;
    DWORD attrs=GetFileAttributesW(path);
    return attrs!=INVALID_FILE_ATTRIBUTES && (attrs&FILE_ATTRIBUTE_DIRECTORY) &&
        !(attrs&FILE_ATTRIBUTE_REPARSE_POINT) && dluma_open_directory_identity(path,&id) &&
        dluma_final_path_equal_or_under(id.final_path,parent);
}
static int chapter_file_name(const WCHAR *name,ChapterFile *out)
{
    unsigned n=0;
    while (name[n]) {
        WCHAR c=name[n];
        if (n+1U>=CHAPTER_FILE_NAME || !((c>=L'a'&&c<=L'z')||(c>=L'A'&&c<=L'Z')||
            (c>=L'0'&&c<=L'9')||c==L'_'||c==L'-'||c==L'.')) return 0;
        out->filename[n]=c;
        out->lower[n]=(char)(c>=L'A'&&c<=L'Z'?c+(L'a'-L'A'):c);
        ++n;
    }
    out->filename[n]=0;out->lower[n]=0;
    return n>=10U && !strcmp(out->lower+n-10U,"_quest.xml");
}
static int chapter_suffix(const WCHAR *name)
{
    size_t n=wcslen(name);const WCHAR *suffix=L"_quest.xml";
    return n>=10U && dluma_wstricmp(name+n-10U,suffix)==0;
}
static int chapter_read(const WCHAR *path,const WCHAR *root,ULONGLONG maximum,
    unsigned *total,char hash[65],char **text,unsigned *length,DlumaChapterProof *proof)
{
    HANDLE file=INVALID_HANDLE_VALUE;BY_HANDLE_FILE_INFORMATION info;LARGE_INTEGER size;
    WCHAR final[DLUMA_MAX_WPATH];char *bytes=0;DWORD read=0;int ok=0;
    if (text) *text=0;
    file=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,0,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,0);
    if (file==INVALID_HANDLE_VALUE || !GetFileInformationByHandle(file,&info) ||
        (info.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)) || info.nNumberOfLinks!=1U ||
        !GetFileSizeEx(file,&size) || size.QuadPart<0 || (ULONGLONG)size.QuadPart>maximum ||
        (ULONGLONG)size.QuadPart>DLUMA_CHAPTER_MAX_TOTAL-*total ||
        !dluma_get_final_path_checked(file,final,DLUMA_ARRAY_COUNT(final)) ||
        !dluma_final_path_equal_or_under(final,root)) goto done;
    if (text) {
        bytes=(char*)dluma_alloc((SIZE_T)size.QuadPart+1U);
        if (!bytes || (size.QuadPart && (!ReadFile(file,bytes,(DWORD)size.QuadPart,&read,0)||read!=(DWORD)size.QuadPart))) goto done;
        bytes[(DWORD)size.QuadPart]=0;
        dluma_sha256_bytes_hex(bytes,(SIZE_T)size.QuadPart,hash);
        *text=bytes;bytes=0;
    } else if (!dluma_sha256_handle_hex(file,maximum,hash)) goto done;
    *total+=(unsigned)size.QuadPart;
    if (length) *length=(unsigned)size.QuadPart;
    if (proof) {
        if (proof->count >= DLUMA_ARRAY_COUNT(proof->files)) goto done;
        proof->files[proof->count++]=file;
        file=INVALID_HANDLE_VALUE;
    }
    ok=1;
done:
    if(bytes)dluma_free(bytes);
    if(file!=INVALID_HANDLE_VALUE)CloseHandle(file);
    return ok;
}
void dluma_chapter_context_release_proof(DlumaChapterProof *proof)
{
    if (!proof) return;
    while (proof->count) CloseHandle(proof->files[--proof->count]);
}
static int chapter_prepare(const WCHAR *project,const char *map,unsigned generation,DlumaChapterContext *out,DlumaChapterProof *proof)
{
    DlumaDirectoryIdentity root;DlumaProjectSourceDescription source;DlumaChapterContext *result=0;
    WCHAR data[DLUMA_MAX_WPATH],quests[DLUMA_MAX_WPATH],folder[DLUMA_MAX_WPATH],path[DLUMA_MAX_WPATH],pattern[DLUMA_MAX_WPATH],wmap[DLUMA_MAX_MAP_NAME],invoke[DLUMA_MAX_MAP_NAME+16];
    ChapterFile *files=0;WIN32_FIND_DATAW find;HANDLE search=INVALID_HANDLE_VALUE;
    char map_lower[DLUMA_MAX_MAP_NAME],invoke_hash[65],fingerprint[65],*invoke_text=0;
    const char *fields[1U+2U*DLUMA_CHAPTER_MAX_XML];unsigned i,count=0,total=0,invoke_size=0;int ok=0;
    if (proof) memset(proof,0,sizeof(*proof));
    if (!project||!generation||!out||!chapter_map(map,map_lower,sizeof(map_lower))||
        GetFileAttributesW(project)==INVALID_FILE_ATTRIBUTES||
        (GetFileAttributesW(project)&FILE_ATTRIBUTE_REPARSE_POINT)||
        !dluma_open_directory_identity(project,&root)||!dluma_classify_project_source(project,&source)||
        dluma_wstricmp(root.final_path,source.canonical_root)!=0||
        !dluma_utf8_to_wide(map_lower,wmap,DLUMA_ARRAY_COUNT(wmap))||
        !dluma_checked_path_join(data,DLUMA_ARRAY_COUNT(data),project,L"data")||!chapter_directory(data,root.final_path)||
        !dluma_checked_path_join(quests,DLUMA_ARRAY_COUNT(quests),data,L"quests")||!chapter_directory(quests,root.final_path)||
        !dluma_checked_path_join(folder,DLUMA_ARRAY_COUNT(folder),quests,wmap)||!chapter_directory(folder,root.final_path))return 0;
    result=(DlumaChapterContext*)dluma_alloc(sizeof(*result));files=(ChapterFile*)dluma_alloc(sizeof(*files)*DLUMA_CHAPTER_MAX_XML);
    if(!result||!files)goto done;memset(result,0,sizeof(*result));memset(files,0,sizeof(*files)*DLUMA_CHAPTER_MAX_XML);
    dluma_wstr_copy(invoke,DLUMA_ARRAY_COUNT(invoke),wmap);dluma_wstr_append(invoke,DLUMA_ARRAY_COUNT(invoke),L"_invoke.scr");
    if(!dluma_checked_path_join(path,DLUMA_ARRAY_COUNT(path),folder,invoke)||
       !chapter_read(path,root.final_path,DLUMA_CHAPTER_MAX_INVOKE,&total,invoke_hash,&invoke_text,&invoke_size,proof)||
       !dluma_chapter_parse_stages(invoke_text,invoke_size,&result->stages)||
       !dluma_checked_path_join(pattern,DLUMA_ARRAY_COUNT(pattern),folder,L"*"))goto done;
    search=FindFirstFileW(pattern,&find);if(search==INVALID_HANDLE_VALUE)goto done;
    do {
        if(!chapter_suffix(find.cFileName))continue;
        if(find.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)goto done;
        if((find.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT)||count==DLUMA_CHAPTER_MAX_XML||!chapter_file_name(find.cFileName,&files[count]))goto done;
        ++count;
    } while(FindNextFileW(search,&find));
    if(GetLastError()!=ERROR_NO_MORE_FILES||!count)goto done;
    FindClose(search);search=INVALID_HANDLE_VALUE;
    for(i=1;i<count;++i){ChapterFile value=files[i];unsigned j=i;while(j&&strcmp(files[j-1].lower,value.lower)>0){files[j]=files[j-1];--j;}files[j]=value;}
    fields[0]=invoke_hash;
    for(i=0;i<count;++i){
        if(i&&!strcmp(files[i-1].lower,files[i].lower))goto done;
        if(!dluma_checked_path_join(path,DLUMA_ARRAY_COUNT(path),folder,files[i].filename)||
           !chapter_read(path,root.final_path,DLUMA_CHAPTER_MAX_XML_BYTES,&total,files[i].hash,0,0,proof))goto done;
        fields[1U+2U*i]=files[i].lower;fields[2U+2U*i]=files[i].hash;
    }
    dluma_sha256_fields_hex("DLUMA_CHAPTER_CONTENT_V1",fields,0,1U+2U*count,fingerprint);
    {const char *tail=source.source_identity;unsigned n=(unsigned)strlen(tail);if(n<64U)goto done;tail+=n-64U;
     for(i=0;i<64U;++i){char c=tail[i];if(!((c>='0'&&c<='9')||(c>='a'&&c<='f')))goto done;result->identity.project[i]=c;}}
    memcpy(result->identity.map,map_lower,strlen(map_lower)+1U);memcpy(result->identity.slot,"default",8U);
    for(i=0;i<32U;++i){char a=fingerprint[i*2U],b=fingerprint[i*2U+1U];unsigned x=(unsigned)(a<='9'?a-'0':a-'a'+10),y=(unsigned)(b<='9'?b-'0':b-'a'+10);result->identity.content_revision[i]=(unsigned char)((x<<4)|y);}
    dluma_wstr_copy(result->project_root,DLUMA_ARRAY_COUNT(result->project_root),root.final_path);result->generation=generation;
    *out=*result;ok=1;
done:
    if(search!=INVALID_HANDLE_VALUE)FindClose(search);
    if(invoke_text)dluma_free(invoke_text);
    if(files)dluma_free(files);
    if(result)dluma_free(result);
    if (!ok && proof) dluma_chapter_context_release_proof(proof);
    return ok;
}
int dluma_chapter_context_prepare(const WCHAR *project,const char *map,unsigned generation,DlumaChapterContext *out)
{
    return chapter_prepare(project,map,generation,out,0);
}
int dluma_chapter_context_prepare_held(const WCHAR *project,const char *map,unsigned generation,DlumaChapterContext *out,DlumaChapterProof *proof)
{
    if (!proof) return 0;
    return chapter_prepare(project,map,generation,out,proof);
}
