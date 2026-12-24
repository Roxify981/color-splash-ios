#include "../CSOriginalCadencePolicy.hpp"
#include <cassert>
#include <cstdio>
int main() {
    const auto invalid=csios::plan(5,120);
    assert(invalid.preference==30 && invalid.hintedHz==30 && invalid.builtinMultiplier==0);
    const auto p=csios::plan(120,120);
    assert(p.preference==120 && p.hintedHz==120 && p.builtinMultiplier==4);
    const auto cap=csios::plan(120,60);
    assert(cap.preference==120 && cap.hintedHz==60 && cap.builtinMultiplier==2);
    const auto mode60=csios::plan(60,120);
    assert(mode60.preference==60 && mode60.hintedHz==60 && mode60.builtinMultiplier==2);
    assert(csios::plan(120,80).hintedHz==80 && csios::plan(120,80).builtinMultiplier==4);
    assert(csios::plan(120,30).builtinMultiplier==0);
    assert(csios::plan(30,120).builtinMultiplier==0);
    assert(csios::plan(120,0).hintedHz==60);
    puts("PASS: FPS setting/hardware cap maps to renderer multiplier only; no native-60 or guest timing changes exposed");
}
