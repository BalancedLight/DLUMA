#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>
#include "../src/dlw_analysis_bridge.h"

DlumaRuntime g_dluma;
static struct { BYTE key[32]; } g_dluma_analysis_bridge;
#include "analysis_bridge_key_functions.generated.h"
void dluma_path_join(WCHAR* out,unsigned int capacity,const WCHAR* left,const WCHAR* right)
{
    size_t a=wcslen(left),b=wcslen(right);
    assert(a+b+2U<=capacity);
    memcpy(out,left,a*sizeof(WCHAR));out[a++]=L'\\';
    memcpy(out+a,right,(b+1U)*sizeof(WCHAR));
}
int dluma_utf8_to_wide(const char* source,WCHAR* target,unsigned int capacity)
{
    unsigned int i;
    for(i=0;source[i]&&i+1U<capacity;++i)target[i]=(WCHAR)(unsigned char)source[i];
    if(source[i])return 0;target[i]=0;return 1;
}
int main(int argc,char** argv)
{
    unsigned int i;
    assert(argc==2);
    memcpy(g_dluma.config.analysis_bridge_state_id,"0123456789abcdef",17);
    if(!strcmp(argv[1],"present")) {
        assert(dluma_analysis_bridge_load_key());
        for(i=0;i<32;++i)assert(g_dluma_analysis_bridge.key[i]==i);
    } else assert(!dluma_analysis_bridge_load_key());
    puts("Native analysis bridge key namespace passed");
    return 0;
}
