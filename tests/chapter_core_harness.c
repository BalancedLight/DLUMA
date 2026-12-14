#include "../src/core/dlw_chapter_core.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>
int main(void) {
 static DlumaChapterStages stages; char key[129],chapter[129];
 const char *script="!QuestStage( s, s, s )\nQuestStage( \"Chapter 1\", \"QuestA\", \"Start\" )\nQuestStage(\"Chapter 2\",\"QuestB\",\"second\")\n";
 assert(dluma_chapter_parse_stages(script,(unsigned)strlen(script),&stages));
 assert(stages.count==2 && dluma_chapter_stage_index(&stages,"Chapter 2","QuestB")==1);
 assert(dluma_chapter_stage_index(&stages,"chapter 2","QuestB")==-1);
 assert(dluma_chapter_stage_index(&stages,"Chapter 2","QuestA")==-1);
 assert(dluma_chapter_should_advance(&stages,"Chapter 1","Chapter 2","QuestB")==1);
 assert(dluma_chapter_should_advance(&stages,"Chapter 2","Chapter 1","QuestA")==0);
 assert(dluma_chapter_should_advance(&stages,"Chapter 2","Chapter 2","QuestB")==0);
 assert(dluma_chapter_should_advance(&stages,"Unknown","Chapter 2","QuestB")==-1);
 {const char *duplicate="!QuestStage(s,s,s)\nQuestStage(\"x\",\"A\",\"Start\")\nQuestStage(\"x\",\"B\",\"Start\")\n";assert(!dluma_chapter_parse_stages(duplicate,(unsigned)strlen(duplicate),&stages));}
 {const char *json="{\"checkpoint\":\"Chapter 2\",\"chapter\":\"Crossing\"}";assert(dluma_chapter_parse_arguments(json,(unsigned)strlen(json),key,sizeof(key),chapter,sizeof(chapter)));assert(!strcmp(key,"Chapter 2")&&!strcmp(chapter,"Crossing"));}
 {const char *json="{\"checkpoint\":\"x\",\"checkpoint\":\"y\"}";assert(!dluma_chapter_parse_arguments(json,(unsigned)strlen(json),key,sizeof(key),chapter,sizeof(chapter)));}
 {const char *json="{\"checkpoint\":\"x\",\"unexpected\":1}";assert(!dluma_chapter_parse_arguments(json,(unsigned)strlen(json),key,sizeof(key),chapter,sizeof(chapter)));}
 {const char *bad="!QuestStage(s,s,s)\n!include(\"extra.scr\")\nQuestStage(\"x\",\"A\",\"Start\")";assert(!dluma_chapter_parse_stages(bad,(unsigned)strlen(bad),&stages));}
 {const char *bad="!QuestStage(s,s,s)\nQuestStage(\"x\",\"A\",\"\")";assert(!dluma_chapter_parse_stages(bad,(unsigned)strlen(bad),&stages));}
 {const char *bad="!QuestStage(s,s,s)\nQuestStage(\"\xff\",\"A\",\"Start\")";assert(!dluma_chapter_parse_stages(bad,(unsigned)strlen(bad),&stages));}
 {const char *bom="\xef\xbb\xbf!QuestStage(s,s,s)\nQuestStage(\"one\",\"A\",\"Start\") // note\n";assert(dluma_chapter_parse_stages(bom,(unsigned)strlen(bom),&stages));}
 puts("chapter validation passed");return 0;
}
