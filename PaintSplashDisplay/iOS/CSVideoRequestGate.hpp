#pragma once
namespace csios {
class VideoRequestGate {
    bool seen=false;
    unsigned fps=0, percent=0, hz=0, multiplier=0;
public:
    void reset() noexcept {seen=false;}
    bool accept(unsigned f,unsigned p,unsigned h,unsigned m) noexcept {
        if(seen&&fps==f&&percent==p&&hz==h&&multiplier==m)return false;
        seen=true;fps=f;percent=p;hz=h;multiplier=m;return true;
    }
};
}
