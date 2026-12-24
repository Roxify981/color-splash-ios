#include "CSTitlePromptRegistry.h"
#include <cassert>
#include <cstring>
#include <thread>
#include <string>
#include <array>
#include <atomic>

int main(){
    CSTitlePromptInfo info{};uint16_t text[32]{},title[32]{};char symbol[32]{};
    assert(cs_title_prompts_copy(0,0,&info,nullptr,0,nullptr,0,nullptr,0)==CS_PROMPT_OK&&!info.bound);
    auto bad=cs_title_prompts_begin(1);assert(bad);
    assert(cs_title_prompts_put(bad,0,"(",1,"[(]",3,"keyboard",8));
    assert(!cs_title_prompts_put(bad,0,"x",1,"x",1,nullptr,0));
    assert(!cs_title_prompts_commit(bad));
    bad=cs_title_prompts_begin(1);assert(!cs_title_prompts_put(bad,29,"x",1,"x",1,nullptr,0));
    assert(!cs_title_prompts_commit(bad));
    const char invalid[]={char(0xf0),char(0x80),char(0x80),char(0x80)};
    bad=cs_title_prompts_begin(1);
    assert(!cs_title_prompts_put(bad,1,invalid,sizeof invalid,nullptr,0,nullptr,0));
    assert(!cs_title_prompts_commit(bad));
    auto a=cs_title_prompts_begin(1);assert(a);
    assert(cs_title_prompts_put(a,0,"(",1,"[(]",3,"keyboard",8));
    assert(cs_title_prompts_copy(0,0,&info,nullptr,0,nullptr,0,nullptr,0)==CS_PROMPT_OK&&!info.bound);
    assert(cs_title_prompts_commit(a));
    assert(cs_title_prompts_copy(0,0,&info,nullptr,0,nullptr,0,nullptr,0)==CS_PROMPT_BUFFER_SMALL);
    assert(info.revision==a&&info.source==1&&info.bound&&info.text_units==1&&info.title_units==3&&info.symbol_bytes==8);
    assert(cs_title_prompts_copy(0,a,&info,text,32,title,32,symbol,32)==CS_PROMPT_OK);
    assert(text[0]=='('&&title[0]=='['&&title[1]=='('&&title[2]==']'&&std::memcmp(symbol,"keyboard",8)==0);
    const uint16_t original[]={'p',0xe000,0xe06c,0xe003,'!'};
    uint16_t rewritten[32]{};size_t used=0;
    assert(cs_title_replace_controller_glyphs(original,5,rewritten,32,&used,false)==CS_GLYPH_CHANGED&&used==7);
    assert(rewritten[0]=='p'&&rewritten[1]=='['&&rewritten[2]=='('&&rewritten[3]==']'&&rewritten[4]==0xe06c&&rewritten[5]==0xe003);
    assert(cs_title_prompt_replacements()==1);
    assert(cs_title_replace_controller_glyphs(original,5,rewritten,1,&used,false)==CS_GLYPH_BUFFER_SMALL&&used==7&&cs_title_prompt_replacements()==1);
    const uint16_t rawTag[]={14,0xe000};
    assert(cs_title_replace_controller_glyphs(rawTag,2,rewritten,32,&used,false)==CS_GLYPH_UNCHANGED);
    auto b=cs_title_prompts_begin(2);assert(b>a);
    const char* cross=u8"✕";const char* arrow=u8"↑";const char* emoji=u8"🎮";
    assert(cs_title_prompts_put(b,0,cross,std::strlen(cross),cross,std::strlen(cross),"xmark.circle",12));
    assert(cs_title_prompts_put(b,10,arrow,std::strlen(arrow),"[Up]",4,nullptr,0));
    assert(cs_title_prompts_put(b,20,emoji,std::strlen(emoji),"[controller]",12,nullptr,0));
    assert(cs_title_prompts_commit(b));
    assert(cs_title_prompts_copy(0,a,&info,text,32,title,32,symbol,32)==CS_PROMPT_STALE&&info.revision==b);
    assert(cs_title_prompts_copy(0,b,&info,text,32,title,32,symbol,32)==CS_PROMPT_OK&&text[0]==0x2715&&info.source==2);
    assert(cs_title_prompts_copy(20,b,&info,text,32,title,32,symbol,32)==CS_PROMPT_OK&&info.text_units==2&&text[0]>=0xd800&&text[0]<=0xdbff&&text[1]>=0xdc00);
    const uint16_t ps[]={0xe000};
    assert(cs_title_replace_controller_glyphs(ps,1,rewritten,32,&used,false)==CS_GLYPH_CHANGED&&used==7&&rewritten[1]=='C');
    assert(cs_title_replace_controller_glyphs(ps,1,rewritten,32,&used,true)==CS_GLYPH_CHANGED&&used==1&&rewritten[0]==0x00d7);
    auto c=cs_title_prompts_begin(0);assert(c>b);cs_title_prompts_abort(c);assert(!cs_title_prompts_commit(c));
    assert(cs_title_prompts_copy(10,b,&info,text,32,title,32,symbol,32)==CS_PROMPT_OK&&text[0]==0x2191);
    std::atomic<bool> done{false};
    std::thread writer([&]{for(int i=0;i<500;++i){auto t=cs_title_prompts_begin(i%2+1);assert(t);assert(cs_title_prompts_put(t,0,"a",1,"a",1,nullptr,0));assert(cs_title_prompts_put(t,1,"b",1,"b",1,nullptr,0));assert(cs_title_prompts_commit(t));}done=true;});
    while(!done.load()){
        auto result=cs_title_prompts_copy(0,0,&info,text,32,title,32,symbol,32);assert(result==CS_PROMPT_OK);
        const auto version=info.revision;
        result=cs_title_prompts_copy(1,version,&info,text,32,title,32,symbol,32);
        assert(result==CS_PROMPT_OK||result==CS_PROMPT_STALE);
    }
    writer.join();cs_title_prompts_clear();
    assert(cs_title_prompts_copy(1,0,&info,text,32,title,32,symbol,32)==CS_PROMPT_OK&&!info.bound&&info.source==0);
}
