#include "dlw_chapter_core.h"
#include "dlw_json_reader.h"
#include <string.h>

static int chapter_utf8(const char *text)
{
    const unsigned char *p = (const unsigned char *)text;
    while (*p) {
        unsigned char c = *p++;
        unsigned need;
        unsigned value;
        unsigned minimum;
        if (c < 0x80U) {
            if (c < 0x20U || c == 0x7fU) return 0;
            continue;
        }
        if (c >= 0xc2U && c <= 0xdfU) { need=1; value=c&0x1fU; minimum=0x80U; }
        else if (c >= 0xe0U && c <= 0xefU) { need=2; value=c&0x0fU; minimum=0x800U; }
        else if (c >= 0xf0U && c <= 0xf4U) { need=3; value=c&0x07U; minimum=0x10000U; }
        else return 0;
        while (need--) {
            c=*p++;
            if ((c&0xc0U)!=0x80U) return 0;
            value=(value<<6)|(c&0x3fU);
        }
        if (value<minimum || value>0x10ffffU || (value>=0xd800U && value<=0xdfffU)) return 0;
    }
    return 1;
}

int dluma_chapter_parse_arguments(const char *text,unsigned size,char *checkpoint,unsigned checkpoint_capacity,char *chapter,unsigned chapter_capacity)
{
    DlumaJsonReader reader;
    int first=1;
    unsigned fields=0;
    char key[32];
    if (!text || !checkpoint || !chapter || !checkpoint_capacity || !chapter_capacity) return 0;
    checkpoint[0]=0;
    chapter[0]=0;
    dluma_json_reader_initialize(&reader,text,size);
    if (!dluma_json_object_begin(&reader)) return 0;
    for (;;) {
        int next=dluma_json_object_next(&reader,&first);
        unsigned bit;
        if (next<0) return 0;
        if (!next) break;
        if (!dluma_json_string(&reader,key,sizeof(key)) || !dluma_json_take(&reader,':')) return 0;
        if (!strcmp(key,"checkpoint")) bit=1U;
        else if (!strcmp(key,"chapter")) bit=2U;
        else return 0;
        if (fields&bit) return 0;
        fields|=bit;
        if (bit==1U) {
            if (!dluma_json_string(&reader,checkpoint,checkpoint_capacity) || !checkpoint[0] || !chapter_utf8(checkpoint)) return 0;
        } else if (!dluma_json_string(&reader,chapter,chapter_capacity) || !chapter_utf8(chapter)) return 0;
    }
    return (fields&1U) && dluma_json_object_end(&reader) && dluma_json_finished(&reader);
}
static int blank(unsigned char c) { return c==' ' || c=='\t' || c=='\r' || c=='\n'; }
static void space(const char **p,const char *end) { while (*p<end && blank((unsigned char)**p)) ++*p; }
static int quoted(const char **p,const char *end,char *out,unsigned cap)
{
    unsigned n=0;
    if (*p>=end || *(*p)++!='"') return 0;
    while (*p<end) {
        unsigned char c=(unsigned char)*(*p)++;
        if (c=='"') { out[n]=0; return n && chapter_utf8(out); }
        if (c=='\\') {
            if (*p>=end) return 0;
            c=(unsigned char)*(*p)++;
            if (c!='\\' && c!='"') return 0;
        }
        if (c<0x20U || c==0x7fU || n+1U>=cap) return 0;
        out[n++]=(char)c;
    }
    return 0;
}
static int stage_declaration(const char *p,const char *end)
{
    static const char expected[]="!QuestStage(s,s,s)";
    unsigned i=0;
    while (p<end) {
        if (blank((unsigned char)*p)) { ++p; continue; }
        if (i>=sizeof(expected)-1U || *p++!=expected[i++]) return 0;
    }
    return i==sizeof(expected)-1U;
}
int dluma_chapter_parse_stages(const char *text,unsigned size,DlumaChapterStages *out)
{
    const char *p,*end;
    DlumaChapterStages result;
    int declared=0;
    if (!text || !out || size>1024U*1024U) return 0;
    p=text;end=text+size;
    memset(&result,0,sizeof(result));
    if (size>=3U && (unsigned char)p[0]==0xefU && (unsigned char)p[1]==0xbbU && (unsigned char)p[2]==0xbfU) p+=3;
    while (p<end) {
        const char *line_end=p;
        char discard[DLUMA_CHAPTER_NAME_CAPACITY];
        unsigned i;
        while (line_end<end && *line_end!='\n') ++line_end;
        space(&p,line_end);
        if (p==line_end || (line_end-p>=2 && p[0]=='/' && p[1]=='/')) {
            p=line_end<end?line_end+1:line_end;continue;
        }
        if (*p=='!') {
            if (declared || !stage_declaration(p,line_end)) return 0;
            declared=1;p=line_end<end?line_end+1:line_end;continue;
        }
        if (line_end-p<10 || memcmp(p,"QuestStage",10)) return 0;
        p+=10;space(&p,line_end);
        if (p==line_end || *p++!='(') return 0;
        space(&p,line_end);
        if (result.count==DLUMA_CHAPTER_MAX_STAGES || !quoted(&p,line_end,result.items[result.count].key,sizeof(result.items[0].key))) return 0;
        space(&p,line_end);
        if (p==line_end || *p++!=',') return 0;
        space(&p,line_end);
        if (!quoted(&p,line_end,result.items[result.count].quest,sizeof(result.items[0].quest))) return 0;
        space(&p,line_end);
        if (p==line_end || *p++!=',') return 0;
        space(&p,line_end);
        if (!quoted(&p,line_end,discard,sizeof(discard))) return 0;
        space(&p,line_end);
        if (p==line_end || *p++!=')') return 0;
        space(&p,line_end);
        if (p<line_end && !(line_end-p>=2 && p[0]=='/' && p[1]=='/')) return 0;
        for (i=0;i<result.count;++i)
            if (!strcmp(result.items[i].key,result.items[result.count].key)) return 0;
        ++result.count;
        p=line_end<end?line_end+1:line_end;
    }
    if (!declared || !result.count) return 0;
    *out=result;
    return 1;
}
int dluma_chapter_stage_index(const DlumaChapterStages *stages,const char *key,const char *quest)
{
    unsigned i;
    if (!stages || !key || !quest) return -1;
    for (i=0;i<stages->count;++i)
        if (!strcmp(stages->items[i].key,key) && !strcmp(stages->items[i].quest,quest)) return (int)i;
    return -1;
}
int dluma_chapter_should_advance(const DlumaChapterStages *stages,const char *previous,const char *reached,const char *quest)
{
    unsigned i;
    int old=-1,next=dluma_chapter_stage_index(stages,reached,quest);
    if (next<0 || !previous || !previous[0]) return -1;
    for (i=0;i<stages->count;++i)
        if (!strcmp(stages->items[i].key,previous)) { old=(int)i;break; }
    if (old<0) return -1;
    return next>old?1:0;
}
