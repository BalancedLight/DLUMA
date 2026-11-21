#ifndef DLW_RESTART_DIALOG_H
#define DLW_RESTART_DIALOG_H
#include <stdint.h>
/* Identity values are comparison tokens only, never dereferenced here. The
 * native adapter must supply freshly qualified live owner/dialog identities. */
typedef struct DlumaRestartDialog {
 uintptr_t owner, dialog;
 unsigned long long generation;
 unsigned int operation, revision;
 unsigned char active;
} DlumaRestartDialog;
static int dluma_restart_dialog_begin(DlumaRestartDialog *s, uintptr_t owner,
 uintptr_t dialog, unsigned long long generation, unsigned int operation,
 unsigned int revision)
{
 if(!s || s->active || !owner || !dialog || !operation) return 0;
 s->owner=owner;s->dialog=dialog;s->generation=generation;
 s->operation=operation;s->revision=revision;s->active=1;return 1;
}
/* Return 1 ONLY for our exact pending response. Unrelated stock responses
 * must retain their original dispatch, including IDs equal to ours. */
static int dluma_restart_dialog_matches(const DlumaRestartDialog *s,
 uintptr_t owner,uintptr_t dialog,unsigned long long generation,unsigned int operation)
{
 return s && s->active && owner && dialog && s->owner==owner &&
 s->dialog==dialog && s->generation==generation && s->operation==operation;
}
static void dluma_restart_dialog_cancel(DlumaRestartDialog *s)
{ if(s) {s->active=0;s->owner=0;s->dialog=0;} }
/* Process-lifetime issue counter. Never recycle IDs after latch cancellation
 * or map teardown: late delivery must not target a later dialog. */
#define DLUMA_RESTART_OPERATION_BASE 0x44000000U
#define DLUMA_RESTART_OPERATION_LIMIT 0x00FFFFFFU
static unsigned int dluma_restart_operation_issue(unsigned int *issued)
{
 if(!issued || *issued>=DLUMA_RESTART_OPERATION_LIMIT)return 0;
 return DLUMA_RESTART_OPERATION_BASE | ++*issued;
}
static int dluma_restart_operation_issued(unsigned int issued,unsigned int operation)
{
 unsigned int serial=operation & DLUMA_RESTART_OPERATION_LIMIT;
 return (operation & 0xFF000000U)==DLUMA_RESTART_OPERATION_BASE &&
        serial!=0 && serial<=issued;
}
/* Response interception cannot be removed while any native request lacks a
 * proved dismissal/disposal. Cancelling a matching latch is NOT retirement. */
typedef struct DlumaRestartDelivery { unsigned int pending; } DlumaRestartDelivery;
static int dluma_restart_delivery_begin(DlumaRestartDelivery *s)
{ if(!s || s->pending==0xFFFFFFFFU)return 0; ++s->pending;return 1; }
static void dluma_restart_delivery_retire(DlumaRestartDelivery *s)
{ if(s && s->pending)--s->pending; }
static int dluma_restart_delivery_can_detach(const DlumaRestartDelivery *s)
{ return s && !s->pending; }
#endif
