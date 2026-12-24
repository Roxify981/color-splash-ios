#include "CSModOverlay.hpp"
#include "CSAssetConversion.hpp"
#include "CSModDiscovery.hpp"
#include "CSAutoModPolicy.hpp"
#include <cassert>
#include "../../QA/CSTempFixture.hpp"
#include <cstdlib>
#include <iostream>
using namespace colorsplash;
namespace fs=std::filesystem;
static void put(const fs::path &p,const std::string &s) { fs::create_directories(p.parent_path()); std::ofstream f(p,std::ios::binary); f.write(s.data(),static_cast<std::streamsize>(s.size())); }
static ModPack pack(const char *id,char digest='a') { return {id,id,"000500001f600b00",std::string(64,digest),0,false,true}; }
// Synthetic conversion test double: no real game texture conversion.
struct FakeConverter final : ModDataConverter {
    bool bad=false;
    std::string stableID() const override {return "fixture";}
    std::string version() const override {return "1";}
    bool supports(ModResourceKind from,const std::string &to) const override {return from==ModResourceKind::dds&&to=="fixture-data";}
    std::optional<std::vector<std::uint8_t>> convert(const ModConversionRequest &,const std::vector<std::uint8_t> &) const override {if(bad)return std::vector<std::uint8_t>{0x7f,'E','L','F'};return std::vector<std::uint8_t>{'F','R','E','S',42};}
    bool validateOutput(const ModConversionRequest &,const std::vector<std::uint8_t> &bytes) const override {return bytes.size()==5&&bytes.back()==42;}
};
int main() {
    fs::path dir=csqa::temporaryFixture("cs_mod_test"), root=dir/"packs"; fs::create_directory(root);
    auto a=pack("a"), b=pack("b",'b');
    put(root/"a/content/Foo/One.bfres","a"); put(root/"a/content/Foo/Two.bfres","a2");
    put(root/"b/content/foo/one.BFRES","b"); put(root/"b/content/foo/Three.bfres","b3");
    ModOverlay overlays(root,{"000500001F600B00",0});
    auto r=overlays.activate({a,b}); assert(r.success && r.activeCount==2);
    auto s=overlays.snapshot(); assert(s->generation==1&&s->active.size()==2);
    assert(s->file("FOO/ONE.BFRES")==root/"b/content/foo/one.BFRES");
    assert(s->directoryEntries("FOO").size()==3 && s->directoryEntries("").size()==1);
    assert(s->file("foo/two.bfres")==root/"a/content/Foo/Two.bfres");
    assert(!s->file("missing") && !s->file("foo/../bad") && !s->file("/foo/one.bfres"));
    assert(overlays.activate({a,b}).success && overlays.snapshot()->generation==1);
    assert(overlays.activate({b,a}).success && overlays.snapshot()->generation==2 && overlays.snapshot()->file("foo/one.bfres")==root/"a/content/Foo/One.bfres");
    assert(overlays.snapshot()->contentSignature!=s->contentSignature && s->file("foo/one.bfres")==root/"b/content/foo/one.BFRES");
    auto wrong=b; wrong.targetTitleID="000500001f600a00"; assert(!overlays.activate({a,wrong}).success && overlays.snapshot()->generation==2);
    wrong=b; wrong.targetVersion=16; assert(!overlays.activate({wrong}).success);
    wrong=b; wrong.targetVersion.reset(); assert(!overlays.activate({wrong}).success); wrong.revisionUnverifiedApproved=true; assert(overlays.activate({wrong}).success);
    auto disabled=a; disabled.enabled=false; assert(overlays.activate({disabled}).success && !overlays.snapshot()->file("foo/one.bfres"));
    assert(!overlays.activate({a,a}).success);
    auto bad=pack("bad"); put(root/"bad/content/x/test.rpx.lz","bad"); assert(!overlays.activate({bad}).success);
    auto magic=pack("magic"); put(root/"magic/content/file.dat",std::string("\x7f" "ELF",4)); assert(!overlays.activate({magic}).success);
    auto tomb=pack("tomb"); put(root/"tomb/content/.deleted_file",""); assert(!overlays.activate({tomb}).success);
    auto symlink=pack("symlink"); fs::create_directories(root/"symlink/content"); fs::create_symlink(root/"a/content/Foo/One.bfres",root/"symlink/content/link.dat"); assert(!overlays.activate({symlink}).success);
    auto collide=pack("collision"); put(root/"collision/content/FILE.dat","x"); put(root/"collision/content/file.DAT","y");
    // Do not mistake a case-insensitive host volume's two spellings of one
    // physical file for two entries. When both entries exist, rejection is
    // still mandatory; when the host coalesces them, both guest spellings
    // must select the one real resource, never a duplicate or stale version.
    std::vector<fs::path> physicalCollision;
    for(const auto &e:fs::directory_iterator(root/"collision/content")) if(modLower(e.path().filename().string())=="file.dat") physicalCollision.push_back(e.path());
    assert(modLower("FILE.dat")==modLower("file.DAT")&&(physicalCollision.size()==1||physicalCollision.size()==2));
    if(physicalCollision.size()==2) {
        assert(!overlays.activate({collide}).success);
    } else {
        assert(overlays.activate({collide}).success);auto single=overlays.snapshot();
        assert(single->directoryEntries("").size()==1&&single->file("FILE.DAT")==physicalCollision.front()&&single->file("file.dat")==physicalCollision.front());
        std::ifstream resource(*single->file("file.dat"));std::string content;std::getline(resource,content);assert(content=="y");
        assert(overlays.activate({}).success&&overlays.snapshot()->active.empty());
    }
    auto shape=pack("shape"); put(root/"shape/content/foo","x"); assert(!overlays.activate({a,shape}).success);
    assert(!overlays.snapshot()->file("foo/one.bfres"));
    ModLimits limits; limits.maxBytesPerPack=2; limits.maxFileBytes=1; ModOverlay limited(root,{"000500001f600b00",0},limits); assert(!limited.activate({a}).success);
    assert(detectModResource({'F','R','E','S'})==ModResourceKind::bfres);
    assert(detectModResource({'D','D','S',' '})==ModResourceKind::dds);
    assert(detectModResource({0x7f,'E','L','F'})==ModResourceKind::blockedExecutable);
    ModConversionRequest c{"textures/a.bfres",std::string(64,'a'),"native-texture","1","bfres","ios-renderer-1",{"000500001f600b00",0},ModResourceKind::dds,128};
    auto key=modConversionIdentity(c); assert(key); c.converterVersion="2"; assert(modConversionIdentity(c)!=key); c.sourceSHA256="invalid"; assert(!modConversionIdentity(c));
    FakeConverter fc; c.converterID="fixture"; c.converterVersion="1"; c.targetFormat="fixture-data"; c.sourceSHA256=std::string(64,'a');
    assert(convertModDataExplicitly(c,{'D','D','S',' '},fc)); assert(!convertModDataExplicitly(c,{'F','R','E','S'},fc));
    fc.bad=true; assert(!convertModDataExplicitly(c,{'D','D','S',' '},fc)); fc.bad=false; c.maxOutputBytes=2; assert(!convertModDataExplicitly(c,{'D','D','S',' '},fc));
    AutoModPolicy policy; auto token=policy.beginScan();
    PreparedModSource sa{"source-a",a,PreparedSourceStatus::readyCompatible},sb{"source-b",b,PreparedSourceStatus::readyCompatible};
    auto stage=sb;stage.status=PreparedSourceStatus::preparing;assert(!policy.plan(token,{sa,stage}).completeScan);
    auto plan=policy.plan(token,{sb,sa});assert(plan.activeLowToHigh.size()==2&&plan.activeLowToHigh[0].id=="a");
    auto prepared=overlays.prepare(plan.activeLowToHigh);assert(prepared.status.success&&overlays.snapshot()->active.empty());
    assert(policy.setEnabled("source-b",false));assert(!policy.publish(plan,overlays,prepared).success&&overlays.snapshot()->active.empty());
    auto plan2=policy.plan(token,{sa,sb});assert(plan2.activeLowToHigh.size()==1&&plan2.disabled.size()==1);
    auto prepared2=overlays.prepare(plan2.activeLowToHigh);assert(policy.publish(plan2,overlays,prepared2).success&&overlays.snapshot()->active.size()==1);
    AutoModPolicy restored(policy.preferences());token=restored.beginScan();sb.pack.contentSHA256=std::string(64,'c');
    assert(restored.plan(token,{sb,sa}).activeLowToHigh.size()==1); // opt-out follows changed source
    auto incomplete=restored.plan(token,{sb},false);assert(!incomplete.completeScan&&!restored.publish(incomplete,overlays,overlays.prepare({})).success);
    assert(restored.setEnabled("source-b",true));assert(restored.setLowToHighPriority({"source-b","source-a"}));auto plan3=restored.plan(token,{sb,sa});assert(plan3.activeLowToHigh.size()==2&&plan3.activeLowToHigh[0].id=="b");
    auto stale=overlays.prepare(plan3.activeLowToHigh);restored.beginScan();assert(!restored.publish(plan3,overlays,stale).success);
    auto docs=dir/"Documents"; fs::create_directory(docs);
    put(docs/"any/nested/mod/content/Textures/a.dat","fixture");
    put(docs/"any/nested/mod/content/other/content/z.dat","not another pack");
    put(docs/"any/nested/mod/content/inside.zip","resource only");
    put(docs/"wiiu/sdcafiine/000500001F600A00/mod/content/data.dat","other region");
    put(docs/"whatever/one.ZIP","archive fixture"); put(docs/"anything/another.rar","archive fixture"); put(docs/"last.7z","archive fixture");
    fs::create_directory_symlink(root,docs/"outside");
    put(docs/"ambiguous/Content/a","a");put(docs/"ambiguous/content/b","b");
    std::vector<fs::path> physicalContent;
    for(const auto &e:fs::directory_iterator(docs/"ambiguous")) if(e.is_directory()&&modLower(e.path().filename().string())=="content") physicalContent.push_back(e.path());
    assert(physicalContent.size()==1||physicalContent.size()==2);
    const bool actualAmbiguity=physicalContent.size()==2;
    auto found=discoverModCandidates(docs,{"000500001f600b00",0});
    // Two distinct content folders are genuinely ambiguous and skipped. A
    // case-insensitive host physically creating one content folder must
    // discover exactly one ordinary candidate at the actual stored path.
    assert(found.complete && found.candidates.size()==(actualAmbiguity?5u:6u) && found.ambiguous==(actualAmbiguity?1u:0u) && found.skippedLinks==1);
    unsigned folders=0,archives=0,mismatches=0,atAmbiguous=0;
    for(auto &item:found.candidates) {
        if(item.kind==ModCandidateKind::folder) ++folders;else ++archives;
        if(item.titleMismatch) ++mismatches;
        if(item.sourceWithinScope==fs::path("ambiguous")) {
            ++atAmbiguous;assert(!actualAmbiguity&&item.kind==ModCandidateKind::folder&&item.contentWithinScope==physicalContent.front().lexically_relative(docs));
        }
    }
    assert(folders==(actualAmbiguity?2u:3u)&&archives==3&&mismatches==1&&atAmbiguous==(actualAmbiguity?0u:1u));
    auto small=discoverModCandidates(docs,{"000500001f600b00",0},{2,64,10}); assert(!small.complete);
    assert(!discoverModCandidates(docs/"outside",{"000500001f600b00",0}).complete);
    fs::remove_all(dir); std::cout<<"Mod overlay and conversion identity checks passed.\n";
}
