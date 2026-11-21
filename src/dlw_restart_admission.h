#ifndef DLUMA_RESTART_ADMISSION_H
#define DLUMA_RESTART_ADMISSION_H
/* CAS linearizes presenter entry with permanent admission closure. No lock is
 * held while native Show/Hide runs; synchronous callbacks cannot deadlock. */
#define DLUMA_RESTART_ADMISSION_CLOSED 0x40000000L
#define DLUMA_RESTART_ADMISSION_COUNT 0x3fffffffL
static int dluma_restart_admission_enter(volatile LONG *state)
{
 LONG before;
 for(;;){before=dluma_atomic_compare_exchange(state,0,0);
  if((before&DLUMA_RESTART_ADMISSION_CLOSED)||((before&DLUMA_RESTART_ADMISSION_COUNT)==DLUMA_RESTART_ADMISSION_COUNT))return 0;
  if(dluma_atomic_compare_exchange(state,before+1,before)==before)return 1;
 }
}
static void dluma_restart_admission_leave(volatile LONG *state)
{dluma_atomic_decrement(state);}
static int dluma_restart_admission_close(volatile LONG *state)
{
 LONG before;
 for(;;){before=dluma_atomic_compare_exchange(state,0,0);
  if(dluma_atomic_compare_exchange(state,before|DLUMA_RESTART_ADMISSION_CLOSED,before)==before)
   return (before&DLUMA_RESTART_ADMISSION_COUNT)==0;
 }
}
#endif
