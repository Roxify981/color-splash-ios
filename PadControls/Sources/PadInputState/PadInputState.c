#include "PadInputState.h"
#include <string.h>
void pad_sources_init(PadSources *s) { memset(s,0,sizeof *s); }
static uint32_t total(PadSources *s){
    uint32_t mask=0; for(int i=0;i<272;++i) mask|=s->slots[i]; return s->mask=mask;
}
uint32_t pad_sources_set(PadSources *s,int32_t slot,uint32_t mask){
    if(slot<0||slot>=272||s->slots[slot]==mask)return s->mask;
    s->slots[slot]=mask;return total(s);
}
uint32_t pad_sources_clear_keys(PadSources *s){ memset(s->slots,0,256*sizeof(s->slots[0]));return total(s); }
