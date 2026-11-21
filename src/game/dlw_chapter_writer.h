#ifndef DLUMA_CHAPTER_WRITER_H
#define DLUMA_CHAPTER_WRITER_H

#include "../dlw_common.h"
#include "../core/dlw_quest_phase.h"

typedef struct DlumaChapterWriteEvent {
    WCHAR project_root[DLUMA_MAX_WPATH];
    char map[129];
    unsigned int generation;
    char quest_id[128];
    char phase_id[128];
    char binding_hash[65];
    char arguments[DLUMA_QUEST_PHASE_MAX_ARGUMENT_BYTES + 1U];
    unsigned int arguments_size;
} DlumaChapterWriteEvent;

/* start/stop are lifecycle operations. submit copies only bounded immutable
 * data and never performs file I/O. A full queue refuses the event. */
int dluma_chapter_writer_start(void);
void dluma_chapter_writer_set_generation(unsigned int generation);
int dluma_chapter_writer_submit(const DlumaChapterWriteEvent *event);
/* On timeout the owner must retain all worker-reachable code/state. */
int dluma_chapter_writer_stop(void);

#endif
