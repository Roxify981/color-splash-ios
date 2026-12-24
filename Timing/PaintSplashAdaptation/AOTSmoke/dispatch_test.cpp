// Original synthetic ABI demonstration; replace with upstream Cpu/PpcFunc ABI
// in a real static integration. No title addresses or proprietary material.
#include <cstdint>
#include <cassert>
#include <cstdio>
struct FakeState { uint32_t value, hleCount; };
struct Entry { uint32_t addr; void (*fn)(FakeState *); };
extern "C" {
    extern const unsigned cs_fake_entry_count;
    extern const Entry cs_fake_entries[];
    void fake_hle(FakeState *p) { p->value *= 3; ++p->hleCount; }
}
void (*lookup(uint32_t a))(FakeState *) {
    for(unsigned i=0;i<cs_fake_entry_count;++i)
        if (cs_fake_entries[i].addr==a) return cs_fake_entries[i].fn;
    return nullptr;
}
int main() {
    FakeState s{1,0};
    assert(cs_fake_entry_count==2);
    assert(lookup(4096)); assert(lookup(8192)); assert(!lookup(12288));
    lookup(4096)(&s); assert(s.value==3 && s.hleCount==0);
    lookup(8192)(&s); assert(s.value==15 && s.hleCount==1);
    puts("PASS: linked two offline-generated native object files; table dispatch and direct host import work without JIT.");
}
