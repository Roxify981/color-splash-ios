#include "CSIOSModCompatibility.h"
#include "CSModOverlay.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
namespace fs=std::filesystem;
using Bytes=std::vector<uint8_t>;
using Decision=CSIOSModDecision;
constexpr uint64_t kPackedLimit=32ull*1024*1024;
constexpr uint64_t kDecodedLimit=0xffffff;
constexpr uint64_t kReadBudget=512ull*1024*1024;
constexpr size_t kMaxEntries=12000,kMaxFiles=4096,kMaxDepth=16,kMaxStrings=20000;
struct Bound { fs::path base,packs; std::string title; uint32_t version; };
std::mutex bindMutex;
std::shared_ptr<const Bound> binding;

struct FormatError : std::runtime_error { using std::runtime_error::runtime_error; };
void require(bool value,const char* error) { if(!value) throw FormatError(error); }
uint16_t be16(const Bytes& v,size_t p){require(p<=v.size()&&v.size()-p>=2,"Truncated resource");return (uint16_t(v[p])<<8)|v[p+1];}
uint32_t be32(const Bytes& v,size_t p){require(p<=v.size()&&v.size()-p>=4,"Truncated resource");return (uint32_t(v[p])<<24)|(uint32_t(v[p+1])<<16)|(uint32_t(v[p+2])<<8)|v[p+3];}
uint32_t le32(const Bytes& v,size_t p){require(p<=v.size()&&v.size()-p>=4,"Truncated wrapper");return uint32_t(v[p])|(uint32_t(v[p+1])<<8)|(uint32_t(v[p+2])<<16)|(uint32_t(v[p+3])<<24);}
uint32_t le24(const Bytes& v,size_t p){require(p<=v.size()&&v.size()-p>=3,"Truncated wrapper");return uint32_t(v[p])|(uint32_t(v[p+1])<<8)|(uint32_t(v[p+2])<<16);}
size_t relptr(const Bytes& b,size_t p,size_t end){
    uint32_t raw=be32(b,p); if(!raw) return 0;
    int64_t delta=raw>0x7fffffffU ? int64_t(raw)-0x100000000LL : int64_t(raw);
    int64_t target=int64_t(p)+delta; require(target>0&&uint64_t(target)<end,"Resource pointer outside data");
    return static_cast<size_t>(target);
}
Bytes unpack(const Bytes& raw){
    require(raw.size()>=17,"Incomplete compressed graphics resource");
    const uint32_t n=le32(raw,0);
    require(n&&n<=kDecodedLimit&&le32(raw,4)==n&&raw[8]==0x13&&raw[12]==0x11&&le24(raw,9)==n&&le24(raw,13)==n,
            "Unrecognized Color Splash compressed graphics format");
    Bytes out;out.reserve(n);size_t p=16;
    auto byte=[&](){require(p<raw.size(),"Truncated compression data");return raw[p++];};
    while(out.size()<n){
        uint8_t flags=byte();
        for(unsigned bit=0;bit<8&&out.size()<n;++bit){
            if(!(flags&(0x80u>>bit))){out.push_back(byte());continue;}
            uint8_t a=byte(),b=byte();uint32_t type=a>>4,len=0,dist=0;
            if(type==0){uint8_t c=byte();len=((a&15)<<4)+(b>>4)+0x11;dist=((b&15)<<8)|c;}
            else if(type==1){uint8_t c=byte(),d=byte();len=((a&15)<<12)+(b<<4)+(c>>4)+0x111;dist=((c&15)<<8)|d;}
            else {len=type+1;dist=((a&15)<<8)|b;}
            ++dist;require(dist<=out.size()&&len<=n-out.size(),"Invalid compressed resource reference");
            for(uint32_t j=0;j<len;++j)out.push_back(out[out.size()-dist]);
        }
    }
    // Nintendo resources may have harmless alignment padding. Do not parse or
    // accept an arbitrary second embedded payload following the stream.
    require(raw.size()-p<=4096&&std::all_of(raw.begin()+p,raw.end(),[](uint8_t b){return b==0;}),"Unexpected compressed resource tail");
    return out;
}
struct Layout {
    uint32_t version=0;
    std::multiset<std::string> strings;
    std::array<std::map<std::string,uint32_t>,12> groups;
};
Layout inspect(const Bytes& b){
    require(b.size()>=0x6c&&be32(b,0)==0x46524553u&&be16(b,8)==0xfeff,"Not Wii U FRES data");
    Layout x;x.version=be32(b,4);
    require(x.version==0x03050002u||x.version==0x03050003u,"Unsupported graphics resource version");
    size_t end=be32(b,0x0c),alignment=be32(b,0x10);
    require(end>=0x6c&&end<=b.size()&&alignment&&alignment<=65536&&!(alignment&(alignment-1)),"Invalid graphics resource bounds");
    size_t pool=relptr(b,0x1c,end),length=be32(b,0x18);
    require(pool>=0x6c&&length<=end-pool,"Invalid graphics string pool");
    const size_t stop=pool+length;
    std::map<size_t,std::string> byOffset;
    for(size_t p=pool;p<stop;){
        require(stop-p>=4&&byOffset.size()<kMaxStrings,"String metadata limit exceeded");
        size_t n=be32(b,p);p+=4;
        require(n<=1024&&n<stop-p&&b[p+n]==0,"Malformed graphics string");
        std::string name(reinterpret_cast<const char*>(b.data()+p),n);
        require(name.find('\0')==std::string::npos,"Malformed graphics identifier");
        byOffset.emplace(p,name);x.strings.insert(name);
        p=(p+n+4)&~size_t(3);require(p<=stop,"Invalid string alignment");
    }
    size_t root=relptr(b,0x14,end);
    require(root&&byOffset.count(root),"Missing graphics root name");
    for(size_t g=0;g<x.groups.size();++g){
        size_t group=relptr(b,0x20+4*g,end),count=be16(b,0x50+2*g);
        require(bool(group)==bool(count),"Mismatched graphics dictionary");
        if(!group) continue;
        require(group>=0x6c&&end-group>=8&&count<=kMaxStrings,"Invalid graphics dictionary");
        size_t span=8+16*(count+1);
        require(be32(b,group)==span&&be32(b,group+4)==count&&span<=end-group,"Invalid graphics dictionary size");
        for(size_t i=0;i<=count;++i){
            size_t e=group+8+16*i;
            require(be16(b,e+4)<=count&&be16(b,e+6)<=count,"Invalid graphics dictionary links");
            size_t key=relptr(b,e+8,end),value=relptr(b,e+12,end);
            if(i==0){require(!key&&!value,"Invalid dictionary sentinel");continue;}
            require(key&&byOffset.count(key)&&value>=0x6c&&end-value>=4,"Invalid graphics dictionary entry");
            uint32_t tag=be32(b,value);
            require(x.groups[g].emplace(byOffset.at(key),tag).second,"Duplicate graphics resource identifier");
        }
    }
    return x;
}
bool supported(const std::string& title,uint32_t v){
    return ((title=="000500001f600a00"||title=="000500001f600900")&&v==16u)
        || (title=="000500001f600b00"&&v==0u);
}
bool regularDirectory(const fs::path& p){return fs::symlink_status(p).type()==fs::file_type::directory;}
bool safeFile(const fs::path& p){return fs::symlink_status(p).type()==fs::file_type::regular&&fs::hard_link_count(p)==1;}
bool stageName(const std::string& p){
    if(p.rfind("pack-",0)==0)return colorsplash::modHex(p.substr(5),48);
    if(p.rfind(".stage-",0)!=0||p.size()!=43)return false;
    const auto id=p.substr(7);for(size_t i=0;i<id.size();++i){
        char c=id[i];bool dash=i==8||i==13||i==18||i==23;
        if(dash?c!='-':!((c>='0'&&c<='9')||(c>='a'&&c<='f')))return false;
    }return true;
}
fs::path baselineFile(fs::path base,const fs::path& rel){
    for(const auto& part:rel){
        if(!regularDirectory(base))return {};
        auto key=colorsplash::modLower(part.string());
        fs::path found;
        size_t count=0;
        for(const auto& e:fs::directory_iterator(base)){
            if(++count>kMaxEntries)return {};
            if(colorsplash::modLower(e.path().filename().string())==key){
                if(!found.empty())return {};
                found=e.path();
            }
        }
        if(found.empty()||fs::symlink_status(found).type()==fs::file_type::symlink)return {};
        base=found;
    }
    return safeFile(base)?base:fs::path();
}
Bytes load(const fs::path& p,uint64_t& remaining){
    require(safeFile(p),"Unsafe private asset");
    const uint64_t n=fs::file_size(p);
    require(n>0&&n<=kPackedLimit&&n<=remaining,"Graphics pack exceeds validation limit");
    std::ifstream in(p,std::ios::binary);require(bool(in),"Cannot read staged graphics asset");
    Bytes result(static_cast<size_t>(n));
    require(bool(in.read(reinterpret_cast<char*>(result.data()),std::streamsize(n))),"Incomplete graphics asset");
    require(in.peek()==std::char_traits<char>::eof(),"Graphics asset changed during validation");
    remaining-=n;return result;
}
struct Result {Decision status;const char* reason;};
Result assess(const Bound& b,const fs::path& requested){
    if(!requested.is_absolute()||requested.filename()!="content"||!stageName(requested.parent_path().filename().string()))
        return {CS_IOS_MOD_INCOMPATIBLE,"Not an app-private pack content directory"};
    if(!regularDirectory(requested.parent_path())||!regularDirectory(requested))
        return {CS_IOS_MOD_INCOMPATIBLE,"Not an app-private pack content directory"};
    fs::path root=fs::canonical(requested);
    if(root.parent_path().parent_path()!=b.packs)
        return {CS_IOS_MOD_INCOMPATIBLE,"Not an app-private pack content directory"};
    size_t entries=0,files=0;uint64_t remaining=kReadBudget;
    bool uncertain=false;std::set<std::string> seen;
    for(fs::recursive_directory_iterator it(root),end;it!=end;++it){
        if(++entries>kMaxEntries||size_t(it.depth())>kMaxDepth)
            return {CS_IOS_MOD_AMBIGUOUS,"Pack exceeds automatic validation limits"};
        auto child=it->path();
        auto rel=child.lexically_relative(root);
        auto name=rel.generic_string(),fold=colorsplash::modLower(name);
        if(!colorsplash::validModRelative(name)||!seen.insert(fold).second)
            return {CS_IOS_MOD_INCOMPATIBLE,"Unsafe or duplicate content path"};
        auto type=fs::symlink_status(child).type();
        if(type==fs::file_type::directory)continue;
        if(type!=fs::file_type::regular||!safeFile(child)||colorsplash::blockedModFileName(child.filename().string()))
            return {CS_IOS_MOD_INCOMPATIBLE,"Only validated data assets may be installed"};
        if(++files>kMaxFiles)return {CS_IOS_MOD_AMBIGUOUS,"Too many files for automatic validation"};
        if(fold.rfind("graphics/",0)!=0||fold.size()<9||fold.compare(fold.size()-9,9,".bfres.lz")!=0){uncertain=true;continue;}
        fs::path orig=baselineFile(b.base,rel);
        if(orig.empty()){uncertain=true;continue;}
        if(fs::file_size(child)>kPackedLimit||fs::file_size(orig)>kPackedLimit){uncertain=true;continue;}
        if(fs::file_size(child)>remaining||fs::file_size(orig)>remaining-fs::file_size(child))
            return {CS_IOS_MOD_AMBIGUOUS,"Pack exceeds automatic validation limits"};
        // Unsupported baseline format is evidence to withhold auto-use, not
        // evidence that a structurally valid user's replacement is corrupt.
        Layout prior;
        try {prior=inspect(unpack(load(orig,remaining)));} catch(const FormatError&){uncertain=true;continue;}
        Layout replacement;
        try {replacement=inspect(unpack(load(child,remaining)));} catch(const FormatError&){return {CS_IOS_MOD_INCOMPATIBLE,"Malformed or unsupported replacement graphics resource"};}
        if(prior.version!=replacement.version||prior.groups!=replacement.groups||prior.strings!=replacement.strings)
            uncertain=true;
    }
    if(!files)return {CS_IOS_MOD_INCOMPATIBLE,"No content files found"};
    if(uncertain)return {CS_IOS_MOD_AMBIGUOUS,"One or more replacement assets need format or title compatibility review"};
    return {CS_IOS_MOD_COMPATIBLE,"Matched native graphics paths and resource identifiers"};
}
unsigned finish(Result r,char* reason,size_t cap){
    if(reason&&cap){size_t n=std::min(cap-1,std::strlen(r.reason));std::memcpy(reason,r.reason,n);reason[n]=0;}
    return unsigned(r.status);
}
}
extern "C" bool cs_ios_bind_content_compatibility(const char* base,const char* packs,const char* id,uint32_t v){
    if(!base||!packs||!id)return false;
    try{
        auto title=colorsplash::modLower(id);
        fs::path root(base),privateRoot(packs);
        if(!supported(title,v)||!root.is_absolute()||!privateRoot.is_absolute()
            ||!regularDirectory(root)||!regularDirectory(privateRoot))return false;
        auto canonicalBase=fs::canonical(root),canonicalPacks=fs::canonical(privateRoot);
        if(canonicalBase==canonicalPacks)return false;
        std::lock_guard<std::mutex> lock(bindMutex);
        if(binding)return false;
        binding=std::make_shared<const Bound>(Bound{canonicalBase,canonicalPacks,title,v});
        return true;
    }catch(...){return false;}
}
extern "C" unsigned cs_ios_assess_content_pack(const char* p,const char* id,uint32_t v,char* reason,size_t cap){
    try{
        std::shared_ptr<const Bound> b;
        {std::lock_guard<std::mutex> lock(bindMutex);b=binding;}
        if(!b||!p||!id||colorsplash::modLower(id)!=b->title||v!=b->version)
            return finish({CS_IOS_MOD_INCOMPATIBLE,"Pack target differs from the running verified title"},reason,cap);
        return finish(assess(*b,fs::path(p)),reason,cap);
    }catch(...){return finish({CS_IOS_MOD_INCOMPATIBLE,"Content validation failed"},reason,cap);}
}
