#include <assert.h>
#include <stdio.h>
#include "../src/dlw_key_edges.h"
int main(void) {
 unsigned char s=0;
 assert(dluma_key_edge(&s,0,1)==0);
 assert(dluma_key_edge(&s,1,1)==1);
 assert(dluma_key_edge(&s,1,1)==0);
 assert(dluma_key_edge(&s,0,1)==-1);
 assert(dluma_key_edge(&s,0,1)==0);
 assert(dluma_key_edge(&s,1,0)==0);
 assert(dluma_key_edge(&s,1,1)==0);
 assert(dluma_key_edge(&s,0,1)==0);
 assert(dluma_key_edge(&s,1,1)==1);
 assert(dluma_key_edge(&s,1,0)==-1);
 assert(dluma_key_edge(&s,0,0)==0);
 assert(dluma_key_edge(&s,0,1)==0);
 puts("12 key edge assertions passed"); return 0;
}
