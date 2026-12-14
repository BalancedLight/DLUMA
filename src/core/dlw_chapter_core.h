#ifndef DLUMA_CHAPTER_CORE_H
#define DLUMA_CHAPTER_CORE_H
#include <stddef.h>
#define DLUMA_CHAPTER_MAX_STAGES 256U
#define DLUMA_CHAPTER_NAME_CAPACITY 129U
typedef struct DlumaChapterStage { char key[DLUMA_CHAPTER_NAME_CAPACITY]; char quest[DLUMA_CHAPTER_NAME_CAPACITY]; char phase[DLUMA_CHAPTER_NAME_CAPACITY]; } DlumaChapterStage;
typedef struct DlumaChapterStages { unsigned count; DlumaChapterStage items[DLUMA_CHAPTER_MAX_STAGES]; } DlumaChapterStages;
int dluma_chapter_parse_arguments(const char *, unsigned, char *, unsigned, char *, unsigned);
int dluma_chapter_parse_stages(const char *, unsigned, DlumaChapterStages *);
int dluma_chapter_stage_index(const DlumaChapterStages *,const char *,const char *);
/* 1=advance, 0=same/earlier, -1=unknown existing progress. */
int dluma_chapter_should_advance(const DlumaChapterStages *,const char *,const char *,const char *);
#endif
