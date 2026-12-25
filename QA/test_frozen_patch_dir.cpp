// Original synthetic startup-guard regression. No title data or iOS signature.
// Uses the production helper and a POSIX model of the former nil-or-count
// guard. The old Foundation API itself is exercised only on iOS.
#include "CSFrozenPatchDir.hpp"
#include "CSTempFixture.hpp"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <sys/stat.h>
#include <unistd.h>

namespace fs=std::filesystem;
using colorsplash::FrozenPatchDirectoryState;
using colorsplash::inspectFrozenPatchDirectory;
using State=FrozenPatchDirectoryState;

static bool formerEmptyDirectoryGuard(const fs::path& root) {
    DIR* d=::opendir((root/"FixedPatches").c_str());
    if(!d)return false; // models a nil contentsOfDirectoryAtURL result
    bool empty=true;
    for(;;) {
        errno=0;
        const dirent* row=::readdir(d);
        if(!row){if(errno!=0)empty=false;break;}
        if(std::strcmp(row->d_name,".")!=0&&std::strcmp(row->d_name,"..")!=0){empty=false;break;}
    }
    return ::closedir(d)==0 && empty;
}
static const char* name(State s) {
    switch(s) {
        case State::Empty:return "Empty";
        case State::Missing:return "Missing";
        case State::Invalid:return "Invalid";
    }
    return "Unknown";
}
static void state(const fs::path& p,State expected) {
    assert(inspectFrozenPatchDirectory(p.string())==expected);
}
static void file(const fs::path& p) {std::ofstream f(p);assert(f.good());f<<"synthetic fixture";f.close();assert(f.good());}
struct Fixture {
    fs::path root=csqa::temporaryFixture("csqa-boot-patch-dir");
    ~Fixture(){std::error_code ec;fs::remove_all(root,ec);}
};
int main(int argc,char** argv) {
    if(argc==3&&std::string(argv[1])=="--inspect"){
        fs::path p(argv[2]);
        std::cout<<name(inspectFrozenPatchDirectory(p.string()))<<" "
                 <<(formerEmptyDirectoryGuard(p)?"old-accept":"old-reject")<<"\n";
        return 0;
    }
    assert(argc==1);
    Fixture f;
    auto bundle=f.root/"Fixture.app";fs::create_directory(bundle);
    auto fixed=bundle/"FixedPatches";
    // Normal signing may discard a ZIP directory-only entry. Former guard
    // conflated genuine missing child with invalid/unreadable content.
    assert(!formerEmptyDirectoryGuard(bundle));
    state(bundle,State::Missing);state(fs::path(bundle.string()+"/"),State::Missing);
    fs::create_directory(fixed);
    assert(formerEmptyDirectoryGuard(bundle));
    state(bundle,State::Empty);state(fs::path(bundle.string()+"///"),State::Empty);
    // Any existing entries, including hidden or nested empty children, fail.
    file(fixed/"enabled.txt");state(bundle,State::Invalid);fs::remove(fixed/"enabled.txt");
    file(fixed/".hidden");state(bundle,State::Invalid);fs::remove(fixed/".hidden");
    fs::create_directory(fixed/"nested");state(bundle,State::Invalid);fs::remove(fixed/"nested");
    auto other=f.root/"outside";fs::create_directory(other);
    fs::create_symlink(other,fixed/"link");state(bundle,State::Invalid);fs::remove(fixed/"link");
    // A truly unreadable directory cannot be claimed empty. If a privileged
    // test runner can still read it, the OS permits access; exercise denial
    // only under an account for which opendir actually fails.
    assert(::chmod(fixed.c_str(),0000)==0);
    DIR* privileged=::opendir(fixed.c_str());
    if(!privileged){state(bundle,State::Invalid);}
    else {::closedir(privileged);}
    assert(::chmod(fixed.c_str(),0700)==0);
    state(bundle,State::Empty);
    fs::remove(fixed);
    file(fixed);state(bundle,State::Invalid);fs::remove(fixed);
    assert(::mkfifo(fixed.c_str(),0600)==0);state(bundle,State::Invalid);fs::remove(fixed);
    fs::create_symlink(other,fixed);state(bundle,State::Invalid);fs::remove(fixed);
    // Dangling symlink is not genuine ENOENT for the child itself.
    fs::create_symlink(f.root/"absent",fixed);state(bundle,State::Invalid);fs::remove(fixed);
    state(bundle,State::Missing);assert(!fs::exists(fixed));
    auto link=f.root/"Alias.app";fs::create_symlink(bundle,link);
    state(link,State::Invalid);state(fs::path(link.string()+"/"),State::Invalid);
    fs::remove(link);fs::create_symlink(f.root/"nonexistent",link);state(link,State::Invalid);
    state(f.root/"missing.app",State::Invalid);state(f.root/"missing.app/child",State::Invalid);
    auto plain=f.root/"plain.app";file(plain);state(plain,State::Invalid);
    assert(inspectFrozenPatchDirectory("")==State::Invalid);
    assert(inspectFrozenPatchDirectory("relative.app")==State::Invalid);
    assert(inspectFrozenPatchDirectory("/")==State::Invalid);
    std::string embeddedNul=bundle.string();embeddedNul.push_back('\0');embeddedNul+="ignore";
    assert(inspectFrozenPatchDirectory(embeddedNul)==State::Invalid);
    std::cout<<"PASS original synthetic guard: missing/empty valid, all invalid path cases rejected";
    if(!privileged)std::cout<<", unreadable fixture rejected";
    std::cout<<". No actual game boot test.\n";
}
