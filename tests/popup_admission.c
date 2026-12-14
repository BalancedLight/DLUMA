#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <assert.h>
#include <stdio.h>
#define dluma_atomic_compare_exchange InterlockedCompareExchange
#define dluma_atomic_decrement InterlockedDecrement
#include "../src/dlw_restart_admission.h"
static int detach(volatile LONG*gate,volatile LONG*pending){return dluma_restart_admission_close(gate)&&InterlockedCompareExchange(pending,0,0)==0;}
int main(void){
 volatile LONG gate=0,pending=0;int old_detach=pending==0;
 assert(old_detach); /* Old tick passed eligibility, no debt reserved yet. */
 assert(dluma_restart_admission_enter(&gate));
 assert(!detach(&gate,&pending)); /* Stop between eligibility and reservation. */
 InterlockedIncrement(&pending); /* Previously admitted native Show may finish. */
 assert(!dluma_restart_admission_enter(&gate));
 InterlockedDecrement(&pending); /* Synchronous callback retires request. */
 assert(!detach(&gate,&pending)); /* Presenter tail still owns admission. */
 dluma_restart_admission_leave(&gate);assert(detach(&gate,&pending));
 gate=0;pending=0;assert(detach(&gate,&pending));assert(!dluma_restart_admission_enter(&gate));
 gate=0;pending=0;assert(dluma_restart_admission_enter(&gate));InterlockedIncrement(&pending);dluma_restart_admission_leave(&gate);
 assert(!detach(&gate,&pending));InterlockedDecrement(&pending);assert(detach(&gate,&pending));
 gate=0;assert(dluma_restart_admission_enter(&gate));assert(dluma_restart_admission_enter(&gate));assert(!detach(&gate,&pending));
 dluma_restart_admission_leave(&gate);assert(!detach(&gate,&pending));dluma_restart_admission_leave(&gate);assert(detach(&gate,&pending));
 puts("old stop-before-reservation detached=1; fixed=0; close-before-entry, synchronous retirement, pending delivery, nested presenters passed");return 0;
}
