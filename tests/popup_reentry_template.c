
#include <assert.h>
#include <stdio.h>
#include <stdint.h>
#include "../src/dlw_restart_state.h"
#include "../src/dlw_restart_dialog.h"
typedef unsigned char BYTE;
typedef int32_t LONG;
typedef uintptr_t ULONG_PTR;
typedef ULONG_PTR (__fastcall *DlumaRestartResponseFn)(void*,unsigned int);
typedef void (__fastcall *DlumaMenuHideFn)(void*,unsigned char);
static struct {unsigned long long active_project_owner_transition_generation;}g_dluma;
static DlumaRestartDialog g_dluma_restart_dialog;
static DlumaRestartDelivery g_dluma_restart_delivery;
static DlumaRestartState g_dluma_ui_restart_state;
static DlumaRestartResponseFn g_dluma_restart_response_original[4][2];
static int g_dluma_registry_active_calls,original_calls,cleanup_calls,binding_ok=1;
static unsigned char modal[0x158];
static void dluma_atomic_increment(volatile int*x){++*x;}
static void dluma_atomic_decrement(volatile int*x){--*x;}
static void dluma_log_pair(const char*a,const char*b,const char*c){(void)a;(void)b;(void)c;}
static int dluma_ui_restart_binding(void*o,void**d,int l){(void)o;*d=modal;return l ? binding_ok : !binding_ok;}
static ULONG_PTR __fastcall original(void*o,unsigned int op){(void)o;(void)op;++original_calls;return 99;}
static void __fastcall cleanup(void*o,unsigned char immediate){(void)o;assert(!immediate);assert(!g_dluma_restart_dialog.active);binding_ok=0;++cleanup_calls;}

static unsigned int g_dluma_restart_operations_issued;
static unsigned int arm(void*owner){unsigned int op=dluma_restart_operation_issue(&g_dluma_restart_operations_issued);assert(op);assert(dluma_restart_delivery_begin(&g_dluma_restart_delivery));*(unsigned int*)(modal+0x108)=op;assert(dluma_restart_dialog_begin(&g_dluma_restart_dialog,(uintptr_t)owner,(uintptr_t)modal,g_dluma.active_project_owner_transition_generation,op,g_dluma_ui_restart_state.revision));return op;}
static ULONG_PTR dluma_ui_restart_response(void *owner,unsigned int operation,
    unsigned int kind,unsigned int negative)
{
    DlumaRestartResponseFn original=g_dluma_restart_response_original[kind][negative];
    ULONG_PTR result=0;
    void *dialog=0;
    dluma_atomic_increment(&g_dluma_registry_active_calls);
    if(dluma_ui_restart_binding(owner,&dialog,1) &&
       *(unsigned int *)((BYTE *)dialog+0x108)==operation &&
       dluma_restart_dialog_matches(&g_dluma_restart_dialog,(uintptr_t)owner,
          (uintptr_t)dialog,g_dluma.active_project_owner_transition_generation,operation)) {
        unsigned int revision=g_dluma_restart_dialog.revision;
        DlumaMenuHideFn cleanup=(DlumaMenuHideFn)(*(void ***)owner)[0x930/8];
        /* Clear first: stock Hide invokes callbacks and can re-enter. Both OK
         * and Escape dismiss this informational notice, never restart the game. */
        dluma_restart_dialog_cancel(&g_dluma_restart_dialog);
        cleanup(owner,0);
        dluma_atomic_decrement((volatile LONG *)&g_dluma_restart_delivery.pending);
        (void)dluma_restart_acknowledge_revision(&g_dluma_ui_restart_state,revision);
        dluma_log_pair("INFO","restart_notice_result",negative?"dismissed":"acknowledged");
    } else if(dluma_restart_operation_issued(g_dluma_restart_operations_issued,operation)) {
        /* Issued IDs remain ours after dismissal, owner invalidation, and map
         * changes. A stale delivery must neither touch a new dialog nor enter
         * the Workshop/Pause gameplay-changing response override. */
        dluma_log_pair("INFO","restart_notice_result","stale_owned_result_ignored");
    } else if(operation==0xFFFFFFFFU && g_dluma_restart_dialog.active &&
              g_dluma_restart_dialog.owner==(uintptr_t)owner) {
        dluma_restart_dialog_cancel(&g_dluma_restart_dialog);
        dluma_log_pair("INFO","restart_notice_result","owned_request_invalidated");
    } else if(original)result=original(owner,operation);
    dluma_atomic_decrement(&g_dluma_registry_active_calls);
    return result;
}

static struct {int queued;} g_dluma_restart_exit;
static void show(void*owner,unsigned op,int type,void*a,void*b,void*c,void*d,void*e){
 (void)type;(void)a;(void)b;(void)c;(void)d;(void)e;
 binding_ok=1;*(unsigned int*)(modal+0x108)=op;
 dluma_ui_restart_response(owner,op,0,0);
}
static void exercise(void *owner,unsigned operation){
 void *dialog=0; int title=0,question=0,ok=0,empty=0;
        g_dluma_restart_exit.queued=0;
        dluma_atomic_increment((volatile LONG *)&g_dluma_restart_delivery.pending);
        show(owner,operation,0,&title,&question,&ok,&empty,&empty);
        /* A synchronous response can retire this delivery before Show returns.
         * Invalidation can also leave its delivery outstanding. In either case
         * this presenter no longer owns the latch or its retirement decision. */
        if(!g_dluma_restart_dialog.active ||
           g_dluma_restart_dialog.operation!=operation)return;

        if(dluma_ui_restart_binding(owner,&dialog,1) &&
           *(unsigned int *)((BYTE *)dialog+0x108)==operation) {
            g_dluma_restart_exit.queued=0;
            dluma_log_pair("INFO","restart_notice","native_dialog_presented");
        } else {
            /* If both links are still empty, no native request survived.
             * Otherwise retain the debt even though this latch is unusable. */
            if(dluma_ui_restart_binding(owner,&dialog,0))
                dluma_atomic_decrement((volatile LONG *)&g_dluma_restart_delivery.pending);
            dluma_restart_dialog_cancel(&g_dluma_restart_dialog);
            dluma_log_pair("WARN","restart_notice","native_dialog_not_bound");
        }

}
int main(void){
 void*table[0x938/8]={0};void**owner=table;unsigned prior;
 table[0x930/8]=(void*)cleanup;
 for(prior=0;prior<=1;++prior){
  unsigned op;g_dluma_restart_delivery.pending=prior;cleanup_calls=0;binding_ok=0;
  dluma_restart_dialog_cancel(&g_dluma_restart_dialog);
  op=dluma_restart_operation_issue(&g_dluma_restart_operations_issued);
  assert(dluma_restart_dialog_begin(&g_dluma_restart_dialog,(uintptr_t)&owner,(uintptr_t)modal,g_dluma.active_project_owner_transition_generation,op,0));
  exercise(&owner,op);
  printf("prior unresolved=%u; cleanup calls=%d; remaining pending=%u; detach admitted=%d\n",prior,cleanup_calls,g_dluma_restart_delivery.pending,dluma_restart_delivery_can_detach(&g_dluma_restart_delivery));
  assert(cleanup_calls==1&&g_dluma_restart_delivery.pending==prior);
  assert(dluma_restart_delivery_can_detach(&g_dluma_restart_delivery)==(prior==0));
 }
 return 0;
}
