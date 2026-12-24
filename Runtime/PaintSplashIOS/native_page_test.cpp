#include "CSIOSNativeTitlePage.h"
#include <cassert>
#include <thread>
int main(){
    assert(!cs_native_title_dialog_visible());
    cs_native_title_dialog_set_visible(true);assert(cs_native_title_dialog_visible());
    cs_native_title_dialog_set_visible(false);assert(!cs_native_title_dialog_visible());
    cs_native_title_dialog_set_visible(true);
    assert(!cs_native_title_page_begin(0));auto a=cs_native_title_page_begin(CS_NATIVE_TITLE_VIDEO);assert(a&&cs_native_title_page_active(a,CS_NATIVE_TITLE_VIDEO));
    assert(!cs_native_title_page_begin(CS_NATIVE_TITLE_MODS));assert(!cs_native_title_page_active(a,CS_NATIVE_TITLE_CONTROLS));
    cs_native_title_page_end(a,CS_NATIVE_TITLE_CONTROLS);assert(cs_native_title_page_active(a,CS_NATIVE_TITLE_VIDEO));
    cs_native_title_page_end(a,CS_NATIVE_TITLE_VIDEO);auto b=cs_native_title_page_begin(CS_NATIVE_TITLE_CONTROLS);assert(b>a&&!cs_native_title_page_active(a,CS_NATIVE_TITLE_VIDEO));
    std::thread t([]{cs_native_title_page_invalidate();});t.join();assert(!cs_native_title_dialog_visible());assert(!cs_native_title_page_active(b,CS_NATIVE_TITLE_CONTROLS));auto c=cs_native_title_page_begin(CS_NATIVE_TITLE_MODS);assert(c>b);cs_native_title_page_end(c,CS_NATIVE_TITLE_MODS);
}
