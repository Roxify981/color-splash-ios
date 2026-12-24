#include "CSGuestMemory.hpp"
#include <cassert>
#include <limits>
#include <iostream>
int main() {
    colorsplash::GuestMemoryWindow a;
    assert(!a.base() && !a.reserve(1,1));
    assert(!a.reserve(std::numeric_limits<std::size_t>::max(),65536));
    assert(a.reserve(4*1024*1024,65536) && a.base() && a.guestBytes()==4*1024*1024);
    assert(reinterpret_cast<std::uintptr_t>(a.base()) % static_cast<unsigned long>(sysconf(_SC_PAGESIZE)) == 0);
    assert(a.base()[a.guardBytes()]==0 && a.base()[a.guestBytes()-1]==0);
    a.base()[a.guardBytes()]=123;a.base()[a.guestBytes()-1]=45;
    assert(a.base()[a.guardBytes()]==123&&a.base()[a.guestBytes()-1]==45);
    assert(!a.reserve(65536*2,65536));
    colorsplash::GuestMemoryWindow b;assert(b.reserve(4*1024*1024,65536));assert(b.base()!=a.base());
    std::cout<<"Guest ordinary-data mapping checks passed.\n";
}
