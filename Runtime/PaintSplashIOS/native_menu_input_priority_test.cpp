#include "CSNativeMenuInputPriority.hpp"
#include <cassert>
int main() {
    constexpr unsigned offTv=1u<<1, menu=1u<<4, ready=1u<<9, wrapperSettings=1u<<10;
    using csios::nativeMenuOwnsTouch;
    assert(!nativeMenuOwnsTouch(false,0,offTv,menu));
    assert(!nativeMenuOwnsTouch(false,offTv|ready|wrapperSettings,offTv,menu));
    assert(!nativeMenuOwnsTouch(false,menu,offTv,menu));
    assert(nativeMenuOwnsTouch(false,offTv|menu|ready,offTv,menu));
    assert(nativeMenuOwnsTouch(true,offTv,offTv,menu));
    assert(nativeMenuOwnsTouch(true,0,offTv,menu));
    assert(!nativeMenuOwnsTouch(false,offTv|ready,offTv,menu));
}
