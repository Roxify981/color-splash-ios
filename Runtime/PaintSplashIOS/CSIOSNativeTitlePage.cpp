#include "CSIOSNativeTitlePage.h"
#include <mutex>
#include <limits>
namespace {
std::mutex mu;
uint64_t current=0,last=0;
unsigned activeKind=0;
bool dialogVisible=false;
bool valid(unsigned kind){return kind>=CS_NATIVE_TITLE_VIDEO&&kind<=CS_NATIVE_TITLE_MODS;}
}
extern "C" uint64_t cs_native_title_page_begin(unsigned kind){
    std::lock_guard<std::mutex> lk(mu);
    if(!valid(kind)||current||last==std::numeric_limits<uint64_t>::max())return 0;
    current=++last;activeKind=kind;return current;
}
extern "C" bool cs_native_title_page_active(uint64_t page,unsigned kind){std::lock_guard<std::mutex> lk(mu);return page&&page==current&&kind==activeKind;}
extern "C" void cs_native_title_page_end(uint64_t page,unsigned kind){std::lock_guard<std::mutex> lk(mu);if(page&&page==current&&kind==activeKind){current=0;activeKind=0;}}
extern "C" void cs_native_title_page_invalidate(){std::lock_guard<std::mutex> lk(mu);current=0;activeKind=0;dialogVisible=false;}
extern "C" void cs_native_title_dialog_set_visible(bool visible){std::lock_guard<std::mutex> lk(mu);dialogVisible=visible;}
extern "C" bool cs_native_title_dialog_visible(){std::lock_guard<std::mutex> lk(mu);return dialogVisible;}
