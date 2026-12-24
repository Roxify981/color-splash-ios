#include "PadInputState.h"
#include <assert.h>
int main(void){
    PadSources s;pad_sources_init(&s);
    assert(s.mask==0 && pad_sources_set(&s,4,1)==1);
    assert(pad_sources_set(&s,4,1)==1);      // keyboard autorepeat
    assert(pad_sources_set(&s,256,1)==1);
    assert(pad_sources_set(&s,4,0)==1);      // touch still owns action
    assert(pad_sources_set(&s,257,2)==3);    // multitouch chord
    assert(pad_sources_set(&s,4,4)==7);
    assert(pad_sources_clear_keys(&s)==3);   // disconnect cannot release touch
    assert(pad_sources_set(&s,256,0)==2);
    assert(pad_sources_set(&s,-1,16)==2 && pad_sources_set(&s,272,32)==2);
    assert(pad_sources_set(&s,271,16)==18);
    assert(pad_sources_set(&s,255,32)==50);
    pad_sources_init(&s);assert(s.mask==0);
}
