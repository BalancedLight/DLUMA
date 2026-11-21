#include <assert.h>
static struct {int queued;} g_dluma_restart_exit;
static unsigned logs;
static void dluma_log_pair(const char*a,const char*b,const char*c){(void)a;(void)b;(void)c;++logs;}
static int dluma_ui_restart_diagnostic(const char *reason)
{
    static const char *seen[32];static unsigned emitted;unsigned i;
    if(!g_dluma_restart_exit.queued){emitted=0;return 0;}
    for(i=0;i<emitted;++i)if(seen[i]==reason)return 0;
    if(emitted>=32)return 0;seen[emitted++]=reason;
    dluma_log_pair("INFO","restart_notice_wait",reason);return 1;
}

int main(void){unsigned i;static const char entered[]="enter",wait[]="wait",late[]="late";
g_dluma_restart_exit.queued=1;
for(i=0;i<1000;++i){dluma_ui_restart_diagnostic(entered);dluma_ui_restart_diagnostic(wait);}
assert(logs==2);assert(dluma_ui_restart_diagnostic(late)==1);assert(logs==3);
g_dluma_restart_exit.queued=0;dluma_ui_restart_diagnostic(entered);
g_dluma_restart_exit.queued=1;assert(dluma_ui_restart_diagnostic(entered)==1);assert(logs==4);return 0;}
