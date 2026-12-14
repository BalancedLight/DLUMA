#ifndef DLW_RESTART_STATE_H
#define DLW_RESTART_STATE_H
#include <string.h>
#define DLUMA_RESTART_ITEMS 128U
#define DLUMA_RESTART_DIGEST 65U
typedef struct DlumaRestartState {
 char baseline[DLUMA_RESTART_ITEMS][DLUMA_RESTART_DIGEST];
 char current[DLUMA_RESTART_ITEMS][DLUMA_RESTART_DIGEST];
 unsigned char seen[DLUMA_RESTART_ITEMS];
 unsigned char pending[DLUMA_RESTART_ITEMS];
 unsigned int revision, acknowledged;
} DlumaRestartState;
/* Call only after a persisted change. Digests represent effective values,
 * not file timestamps. A failed write must never call this function. */
static int dluma_restart_record(DlumaRestartState *s, unsigned int index,
 const char *before, const char *after, int restart_required)
{
 if (!s || index >= DLUMA_RESTART_ITEMS || !before || !after ||
     strlen(before) >= DLUMA_RESTART_DIGEST || strlen(after) >= DLUMA_RESTART_DIGEST)
  return 0;
 if (!restart_required) return 1;
 if (!s->seen[index]) {
  memcpy(s->baseline[index],before,strlen(before)+1); memcpy(s->current[index],before,strlen(before)+1);s->seen[index]=1;
 }
 if (!strcmp(s->current[index],after)) return 1;
 memcpy(s->current[index],after,strlen(after)+1);
 s->pending[index]=(unsigned char)(strcmp(s->baseline[index],after)!=0);
 if (++s->revision == 0) { s->revision=1; s->acknowledged=0; }
 return 1;
}
static unsigned int dluma_restart_pending_count(const DlumaRestartState *s)
{
 unsigned int i,count=0;
 if (!s) return 0;
 for(i=0;i<DLUMA_RESTART_ITEMS;++i) count+=s->pending[i]!=0;
 return count;
}
static int dluma_restart_needs_notice(const DlumaRestartState *s)
{ return s && s->revision!=s->acknowledged && dluma_restart_pending_count(s)!=0; }
/* A dialog may outlive another settings edit. Never acknowledge a revision
 * the displayed notice did not represent. */
static int dluma_restart_acknowledge_revision(DlumaRestartState *s, unsigned int revision)
{ if(!s || s->revision != revision) return 0; s->acknowledged=revision; return 1; }
static void dluma_restart_acknowledge(DlumaRestartState *s)
{ if(s) (void)dluma_restart_acknowledge_revision(s,s->revision); }
#endif
