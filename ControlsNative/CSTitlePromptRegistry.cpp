#include "CSTitlePromptRegistry.h"
#include <array>
#include <atomic>
#include <algorithm>
#include <cstring>
#include <limits>
#include <mutex>
#include <string>
#include <vector>

namespace {
constexpr size_t maxFieldBytes=4096,maxOutputUnits=4096;
std::atomic<uint64_t> glyphReplacements{0};
// Set once from UIKit before guest boot, not an input-profile or gameplay mode.
std::atomic<unsigned> screenDevice{0};
struct Entry {bool bound=false;std::vector<uint16_t> text,title;std::string symbol;};
struct Snapshot {uint64_t revision=0;uint32_t source=0;std::array<Entry,CS_TITLE_PROMPT_COUNT> rows;};
struct State {std::mutex lock;uint64_t next=0;Snapshot current,pending;bool building=false,failed=false;} state;
uint64_t issue(){if(state.next==UINT64_MAX)return 0;return ++state.next;}
bool utf16(const char* in,size_t n,std::vector<uint16_t>& out){
    if(n>maxFieldBytes||(!in&&n))return false;
    size_t i=0;while(i<n){
        const uint8_t a=static_cast<uint8_t>(in[i++]);uint32_t v=0,min=0;unsigned more=0;
        if(a<0x80){v=a;if(!v)return false;}
        else if((a&0xe0)==0xc0){v=a&0x1f;more=1;min=0x80;}
        else if((a&0xf0)==0xe0){v=a&0x0f;more=2;min=0x800;}
        else if((a&0xf8)==0xf0){v=a&7;more=3;min=0x10000;}
        else return false;
        if(more>n-i)return false;
        while(more--){const uint8_t b=static_cast<uint8_t>(in[i++]);if((b&0xc0)!=0x80)return false;v=(v<<6)|(b&0x3f);}
        if(v<min||v>0x10ffff||(v>=0xd800&&v<=0xdfff))return false;
        if(v<=0xffff)out.push_back(static_cast<uint16_t>(v));
        else {v-=0x10000;out.push_back(static_cast<uint16_t>(0xd800+(v>>10)));out.push_back(static_cast<uint16_t>(0xdc00+(v&0x3ff)));}
    }
    return true;
}
}
extern "C" void cs_title_screen_device(unsigned device){
    if(device==1||device==2)screenDevice.store(device,std::memory_order_release);
}
extern "C" uint64_t cs_title_prompts_begin(uint32_t source){
    if(source>2)return 0;
    std::lock_guard<std::mutex> l(state.lock);
    uint64_t token=issue();if(!token)return 0;
    state.pending=Snapshot{};state.pending.revision=token;state.pending.source=source;state.building=true;state.failed=false;return token;
}
extern "C" bool cs_title_prompts_put(uint64_t token,uint32_t action,
    const char* text,size_t textBytes,const char* titleSafe,size_t titleBytes,
    const char* symbol,size_t symbolBytes){
    if(!token)return false;
    Entry e{};std::vector<uint16_t> checkedSymbol;
    const bool valid=action<CS_TITLE_PROMPT_COUNT&&utf16(text,textBytes,e.text)&&
        utf16(titleSafe,titleBytes,e.title)&&utf16(symbol,symbolBytes,checkedSymbol);
    if(valid&&symbolBytes)e.symbol.assign(symbol,symbolBytes);
    e.bound=true;
    std::lock_guard<std::mutex> l(state.lock);
    if(!state.building||state.pending.revision!=token||state.failed)return false;
    if(!valid||state.pending.rows[action].bound){state.failed=true;return false;}
    state.pending.rows[action]=std::move(e);return true;
}
extern "C" bool cs_title_prompts_commit(uint64_t token){
    std::lock_guard<std::mutex> l(state.lock);
    if(!token||!state.building||state.pending.revision!=token||state.failed)return false;
    state.current=std::move(state.pending);state.pending=Snapshot{};state.building=false;return true;
}
extern "C" void cs_title_prompts_abort(uint64_t token){
    std::lock_guard<std::mutex> l(state.lock);
    if(state.building&&state.pending.revision==token){state.pending=Snapshot{};state.building=false;}
}
extern "C" void cs_title_prompts_clear(){
    std::lock_guard<std::mutex> l(state.lock);
    state.current=Snapshot{};state.current.revision=issue();state.pending=Snapshot{};state.building=false;
}
extern "C" uint32_t cs_title_prompts_copy(uint32_t action,uint64_t expectedRevision,
    CSTitlePromptInfo* info,uint16_t* text,size_t textCapacity,
    uint16_t* titleSafe,size_t titleCapacity,char* symbol,size_t symbolCapacity){
    if(!info||action>=CS_TITLE_PROMPT_COUNT)return CS_PROMPT_INVALID;
    std::lock_guard<std::mutex> l(state.lock);
    const Snapshot& s=state.current;const Entry& e=s.rows[action];
    *info={s.revision,s.source,e.bound?1u:0u,e.text.size(),e.title.size(),e.symbol.size()};
    if(expectedRevision&&expectedRevision!=s.revision)return CS_PROMPT_STALE;
    if((!text&&!e.text.empty())||(!titleSafe&&!e.title.empty())||(!symbol&&!e.symbol.empty())||
       textCapacity<e.text.size()||titleCapacity<e.title.size()||symbolCapacity<e.symbol.size())return CS_PROMPT_BUFFER_SMALL;
    if(!e.text.empty())std::copy(e.text.begin(),e.text.end(),text);
    if(!e.title.empty())std::copy(e.title.begin(),e.title.end(),titleSafe);
    if(!e.symbol.empty())std::memcpy(symbol,e.symbol.data(),e.symbol.size());
    return CS_PROMPT_OK;
}

namespace {
constexpr uint16_t asciiLower(uint16_t c){return c>=u'A'&&c<=u'Z'?c+32:c;}
constexpr bool asciiWord(uint16_t c){return (asciiLower(c)>=u'a'&&asciiLower(c)<=u'z')||
    (c>=u'0'&&c<=u'9')||c==u'_';}
constexpr bool wordOrPath(uint16_t c){return asciiWord(c)||c==u'/'||c==u'\\';}
constexpr char16_t screenPhrase[]=u"gamepad screen";
constexpr size_t screenPhraseUnits=sizeof(screenPhrase)/sizeof(screenPhrase[0])-1;
bool screenPhraseAt(const uint16_t* source,size_t units,size_t at,bool previousWord){
    if(previousWord||at>units||units-at<screenPhraseUnits)return false;
    for(size_t j=0;j<screenPhraseUnits;++j)
        if(asciiLower(source[at+j])!=screenPhrase[j])return false;
    const size_t end=at+screenPhraseUnits;
    return end==units||(!wordOrPath(source[end])&&!(source[end]==u'.'&&end+1<units&&asciiWord(source[end+1])));
}
std::u16string screenWording(unsigned device){
    return device==1?u"iPad screen":device==2?u"iPhone screen":u"";
}
int controllerAction(uint16_t c){
    // These exact private-use glyph meanings exist in public pinned
    // battle_marks::kGlyphs; the stock GamePad touch code is deliberately absent.
    switch(c){
        case 0xe000:return 0;case 0xe001:return 1;case 0xe002:return 2;case 0xe003:return 3;
        case 0xe052:return 4;case 0xe053:return 5;case 0xe054:return 6;case 0xe055:return 7;
        case 0xe045:return 8;case 0xe046:return 9;default:return -1;
    }
}
std::u16string safeLabel(const Entry& e,uint32_t shapes,uint32_t source){
    // Native keyboard/title-safe strings are ASCII. The public title input
    // glyph path knows the four PS shapes; unsupported generic fonts get names.
    if(e.title.size()==1){
        switch(e.title[0]){
            // Only a Nintendo-controller mark publisher sends unbracketed
            // uppercase face labels. Use the verified stock title face glyphs
            // from controllerAction rather than replacing an icon with ASCII.
            // Keyboard and Xbox marks are always bracketed, preserving actual
            // key labels and never accidentally selecting these PUA glyphs.
            case 'A': if(source==2)return u"\ue000";break;
            case 'B': if(source==2)return u"\ue001";break;
            case 'X': if(source==2)return u"\ue002";break;
            case 'Y': if(source==2)return u"\ue003";break;
            case 0x2715:return (shapes&CS_GLYPH_SHAPE_CROSS)?u"\u00d7":u"[Cross]";
            case 0x25cb:return (shapes&CS_GLYPH_SHAPE_CIRCLE)?u"\u25cb":u"[Circle]";
            case 0x25a1:return (shapes&CS_GLYPH_SHAPE_SQUARE)?u"\u25a1":u"[Square]";
            case 0x25b3:return (shapes&CS_GLYPH_SHAPE_TRIANGLE)?u"\u25b3":u"[Triangle]";
        }
    }
    std::u16string out;
    for(uint16_t c:e.title){if(c<32||c>126)return {};out.push_back(static_cast<char16_t>(c));}
    return out;
}
}
extern "C" uint32_t cs_title_replace_controller_glyphs_with_shapes(const uint16_t* source,size_t units,
    uint16_t* out,size_t capacity,size_t* written,uint32_t shapes){
    if(!written||(!source&&units)||units>4096||shapes&~CS_GLYPH_SHAPES_ALL)return CS_GLYPH_INVALID;
    *written=0;
    // Validate plain resolved text. Raw tag/control streams require their own
    // format-aware title callback and cannot be blindly rewritten.
    for(size_t i=0;i<units;i++)if(!source[i]||source[i]==0x000e||source[i]==0x000f)return CS_GLYPH_UNCHANGED;
    std::lock_guard<std::mutex> l(state.lock);
    const auto wording=screenWording(screenDevice.load(std::memory_order_acquire));
    if(!state.current.source&&wording.empty())return CS_GLYPH_UNCHANGED;
    std::u16string modified;modified.reserve(units);
    uint64_t changed=0;
    bool wordingChanged=false;
    for(size_t i=0;i<units;i++){
        if(!wording.empty()&&screenPhraseAt(source,units,i,i&&wordOrPath(source[i-1]))){
            if(wording.size()>maxOutputUnits-modified.size())return CS_GLYPH_INVALID;
            modified+=wording;i+=screenPhraseUnits-1;wordingChanged=true;continue;
        }
        const uint16_t c=source[i];const int a=controllerAction(c);
        if(state.current.source&&a>=0&&state.current.rows[static_cast<size_t>(a)].bound){
            const auto label=safeLabel(state.current.rows[static_cast<size_t>(a)],shapes,state.current.source);
            if(!label.empty() && !(label.size()==1 && label.front()==c)){
                if(label.size()>maxOutputUnits-modified.size())return CS_GLYPH_INVALID;
                modified+=label;++changed;continue;
            }
        }
        if(modified.size()==maxOutputUnits)return CS_GLYPH_INVALID;
        modified.push_back(static_cast<char16_t>(c));
    }
    if(!changed&&!wordingChanged)return CS_GLYPH_UNCHANGED;
    *written=modified.size();
    if(!out||capacity<modified.size())return CS_GLYPH_BUFFER_SMALL;
    std::copy(modified.begin(),modified.end(),out);glyphReplacements.fetch_add(changed,std::memory_order_relaxed);
    return CS_GLYPH_CHANGED;
}
extern "C" uint32_t cs_title_replace_controller_glyphs(const uint16_t* source,size_t units,
    uint16_t* out,size_t capacity,size_t* written,bool shapes){
    return cs_title_replace_controller_glyphs_with_shapes(source,units,out,capacity,written,shapes?CS_GLYPH_SHAPES_ALL:0);
}
extern "C" uint64_t cs_title_prompt_replacements(){return glyphReplacements.load(std::memory_order_relaxed);}

extern "C" uint32_t cs_title_replace_msbt_controller_glyphs_with_shapes(const uint16_t* source,size_t units,
    uint16_t* out,size_t capacity,size_t* written,uint64_t* revision,uint32_t shapes){
    if(!written||!revision||(!source&&units)||units>4096||shapes&~CS_GLYPH_SHAPES_ALL)return CS_GLYPH_INVALID;
    *written=0;*revision=0;
    std::lock_guard<std::mutex> l(state.lock);*revision=state.current.revision;
    const auto wording=screenWording(screenDevice.load(std::memory_order_acquire));
    if(!state.current.source&&wording.empty())return CS_GLYPH_UNCHANGED;
    std::u16string modified;modified.reserve(units);
    bool changed=false,previousWord=false;
    for(size_t i=0;i<units;){
        const uint16_t c=source[i];
        if(c==0)return CS_GLYPH_INVALID;
        if(c==0x000e||c==0x000f){
            size_t span;
            if(c==0x000e){
                if(units-i<4 || (source[i+3]&1))return CS_GLYPH_INVALID;
                span=4u+source[i+3]/2u;
            }else span=3;
            if(span>units-i||span>maxOutputUnits-modified.size())return CS_GLYPH_INVALID;
            for(size_t j=0;j<span;++j)modified.push_back(static_cast<char16_t>(source[i+j]));
            i+=span;continue;
        }
        if(!wording.empty()&&screenPhraseAt(source,units,i,previousWord)){
            if(wording.size()>maxOutputUnits-modified.size())return CS_GLYPH_INVALID;
            modified+=wording;i+=screenPhraseUnits;changed=true;previousWord=true;continue;
        }
        ++i;previousWord=wordOrPath(c);
        const int a=controllerAction(c);
        if(state.current.source&&a>=0&&state.current.rows[static_cast<size_t>(a)].bound){
            const auto label=safeLabel(state.current.rows[static_cast<size_t>(a)],shapes,state.current.source);
            if(!label.empty() && !(label.size()==1 && label.front()==c)){
                if(label.size()>maxOutputUnits-modified.size())return CS_GLYPH_INVALID;
                modified+=label;changed=true;continue;
            }
        }
        if(modified.size()==maxOutputUnits)return CS_GLYPH_INVALID;
        modified.push_back(static_cast<char16_t>(c));
    }
    if(!changed)return CS_GLYPH_UNCHANGED;
    *written=modified.size();
    if(!out||capacity<modified.size())return CS_GLYPH_BUFFER_SMALL;
    std::copy(modified.begin(),modified.end(),out);
    return CS_GLYPH_CHANGED;
}

extern "C" uint32_t cs_title_replace_msbt_controller_glyphs(const uint16_t* source,size_t units,
    uint16_t* out,size_t capacity,size_t* written,uint64_t* revision,bool shapes){
    return cs_title_replace_msbt_controller_glyphs_with_shapes(source,units,out,capacity,written,revision,shapes?CS_GLYPH_SHAPES_ALL:0);
}
