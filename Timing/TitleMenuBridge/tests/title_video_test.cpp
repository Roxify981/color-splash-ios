#include "../CSTitleVideoSettings.hpp"
#include <cassert>
#include <cstdio>
#include <cmath>
using namespace csios;
struct Recorder final : TitleVideoTarget {
    bool failSave=false;
    unsigned stores=0, queues=0;
    TitleVideoPreferences saved{};
    TitleVideoConfiguration applied{};
    bool store(TitleVideoPreferences p) noexcept override {
        if(failSave) return false;
        ++stores; saved=p; return true;
    }
    void queue(TitleVideoConfiguration conf) noexcept override {
        ++queues; applied=conf;
    }
};
int main() {
    Recorder rec;
    TitlePageGate shared;
    TitleVideoSettings set(rec,{123,123},120,shared);
    assert(set.current().fps==30 && set.current().gamePadPercent==100);
    set.restoreAtBoot(); assert(rec.queues==1 && rec.stores==0);
    assert(rec.applied.presentation.builtinMultiplier==0);
    assert(set.activate(4,TitleVideoRow::fps,2)==TitleMenuResult::inactive);
    assert(!set.openVerifiedTitlePage(0));
    assert(shared.open(3,TitlePageKind::controls));
    assert(!set.openVerifiedTitlePage(4));
    shared.close(3,TitlePageKind::mods); // wrong page kind cannot close controls
    assert(!set.openVerifiedTitlePage(4));
    shared.close(3,TitlePageKind::controls);
    assert(set.openVerifiedTitlePage(4));
    assert(!set.openVerifiedTitlePage(5));
    assert(set.activate(5,TitleVideoRow::fps,2)==TitleMenuResult::inactive);
    assert(set.activate(4,TitleVideoRow::fps,3)==TitleMenuResult::invalid);
    assert(set.activate(4,TitleVideoRow::fps,0)==TitleMenuResult::unchanged);
    assert(rec.queues==1 && rec.stores==0);
    assert(set.activate(4,TitleVideoRow::fps,2)==TitleMenuResult::applied);
    assert(rec.queues==2 && rec.stores==1);
    assert(rec.saved.fps==120 && rec.applied.presentation.builtinMultiplier==4);
    assert(set.activate(4,TitleVideoRow::gamePadResolution,3)==TitleMenuResult::applied);
    assert(rec.stores==2 && rec.queues==3);
    assert(rec.saved.gamePadPercent==150 && rec.applied.stored.gamePadPercent==150);
    set.displayChanged(60);
    assert(rec.stores==2 && rec.queues==4);
    assert(rec.applied.stored.fps==120 && rec.applied.presentation.hintedHz==60 && rec.applied.presentation.builtinMultiplier==2);
    rec.failSave=true;
    assert(set.activate(4,TitleVideoRow::gamePadResolution,0)==TitleMenuResult::saveFailed);
    assert(rec.applied.stored.gamePadPercent==150 && set.current().gamePadPercent==150 && rec.queues==4);
    rec.failSave=false;
    assert(set.activate(4,TitleVideoRow::gamePadResolution,0)==TitleMenuResult::applied);
    assert(rec.applied.stored.gamePadPercent==0);
    set.closeTitlePage(5);
    assert(set.activate(4,TitleVideoRow::fps,1)==TitleMenuResult::applied);
    set.closeTitlePage(4);
    assert(set.activate(4,TitleVideoRow::fps,2)==TitleMenuResult::inactive);
    assert(!set.openVerifiedTitlePage(4));
    assert(set.openVerifiedTitlePage(6)); set.invalidatePage();
    assert(set.activate(6,TitleVideoRow::fps,2)==TitleMenuResult::inactive);
    puts("PASS: title-page context, resolution/FPS validation, persistent settings, renderer-only requests, device cap, stale events and failed persistence");
}
