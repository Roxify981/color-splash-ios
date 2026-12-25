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
    const uint16_t msbt[]={'p',0x000e,2,1,4,0xe000,0,0xe000,0x000f,2,1,0xe06c};
    uint64_t rev=0;
    assert(cs_title_replace_msbt_controller_glyphs(msbt,12,rewritten,32,&used,&rev,false)==CS_GLYPH_CHANGED&&used==14&&rev==a);
    for(unsigned j=0;j<7;++j)assert(rewritten[j]==msbt[j]);
    assert(rewritten[7]=='['&&rewritten[8]=='('&&rewritten[9]==']'&&rewritten[10]==0xf&&rewritten[13]==0xe06c);
    const uint16_t oddTag[]={0x000e,1,2,3,0,0};
    assert(cs_title_replace_msbt_controller_glyphs(oddTag,6,rewritten,32,&used,&rev,false)==CS_GLYPH_INVALID);
    assert(cs_title_replace_msbt_controller_glyphs(rawTag,2,rewritten,32,&used,&rev,false)==CS_GLYPH_INVALID);

    auto b=cs_title_prompts_begin(2);assert(b>a);
    const char* cross="\xe2\x9c\x95";const char* arrow="\xe2\x86\x91";const char* emoji="\xf0\x9f\x8e\xae";
    assert(cs_title_prompts_put(b,0,cross,std::strlen(cross),cross,std::strlen(cross),"xmark.circle",12));
    const char* circle="\xe2\x97\x8b";assert(cs_title_prompts_put(b,1,circle,std::strlen(circle),circle,std::strlen(circle),nullptr,0));
    assert(cs_title_prompts_put(b,10,arrow,std::strlen(arrow),"[Up]",4,nullptr,0));
    assert(cs_title_prompts_put(b,20,emoji,std::strlen(emoji),"[controller]",12,nullptr,0));
    assert(cs_title_prompts_commit(b));
    assert(cs_title_prompts_copy(0,a,&info,text,32,title,32,symbol,32)==CS_PROMPT_STALE&&info.revision==b);
    assert(cs_title_prompts_copy(0,b,&info,text,32,title,32,symbol,32)==CS_PROMPT_OK&&text[0]==0x2715&&info.source==2);
    assert(cs_title_prompts_copy(20,b,&info,text,32,title,32,symbol,32)==CS_PROMPT_OK&&info.text_units==2&&text[0]>=0xd800&&text[0]<=0xdbff&&text[1]>=0xdc00);
    const uint16_t ps[]={0xe000};
    assert(cs_title_replace_controller_glyphs(ps,1,rewritten,32,&used,false)==CS_GLYPH_CHANGED&&used==7&&rewritten[1]=='C');
    assert(cs_title_replace_controller_glyphs(ps,1,rewritten,32,&used,true)==CS_GLYPH_CHANGED&&used==1&&rewritten[0]==0x00d7);
    const uint16_t pairPS[]={0xe000,0xe001};
    assert(cs_title_replace_msbt_controller_glyphs_with_shapes(pairPS,2,rewritten,32,&used,&rev,CS_GLYPH_SHAPE_CROSS)==CS_GLYPH_CHANGED&&used==9&&rewritten[0]==0xd7&&rewritten[1]=='['&&rewritten[2]=='C');
    assert(cs_title_replace_msbt_controller_glyphs_with_shapes(pairPS,2,rewritten,32,&used,&rev,CS_GLYPH_SHAPES_ALL)==CS_GLYPH_CHANGED&&used==2&&rewritten[0]==0xd7&&rewritten[1]==0x25cb);
    assert(cs_title_replace_controller_glyphs_with_shapes(pairPS,2,rewritten,32,&used,CS_GLYPH_SHAPE_CROSS)==CS_GLYPH_CHANGED&&used==9&&rewritten[0]==0xd7);
    auto c=cs_title_prompts_begin(0);assert(c>b);cs_title_prompts_abort(c);assert(!cs_title_prompts_commit(c));
    assert(cs_title_prompts_copy(10,b,&info,text,32,title,32,symbol,32)==CS_PROMPT_OK&&text[0]==0x2191);
    // Exercise the same verified stock glyph in a world/tutorial text path,
    // switching every physical input family and remapping the actual action.
    // A literal A or unknown icon is never rewritten as a guessed button.
    const uint16_t sameAction[]={'A',' ',0xe000,0xe06c};
    auto keyboard=cs_title_prompts_begin(1);
    assert(cs_title_prompts_put(keyboard,0,"J",1,"[J]",3,"keyboard",8));
    assert(cs_title_prompts_commit(keyboard));
    assert(cs_title_replace_controller_glyphs(sameAction,4,rewritten,32,&used,false)==CS_GLYPH_CHANGED&&used==6);
    assert(rewritten[0]=='A'&&rewritten[2]=='['&&rewritten[3]=='J'&&rewritten[4]==']'&&rewritten[5]==0xe06c);
    assert(cs_title_replace_msbt_controller_glyphs(sameAction,4,rewritten,32,&used,&rev,false)==CS_GLYPH_CHANGED&&rev==keyboard&&rewritten[3]=='J');
    auto xbox=cs_title_prompts_begin(2);
    assert(cs_title_prompts_put(xbox,0,"B",1,"[B]",3,"b.circle",8));
    assert(cs_title_prompts_commit(xbox));
    assert(cs_title_replace_controller_glyphs(sameAction,4,rewritten,32,&used,false)==CS_GLYPH_CHANGED&&used==6&&rewritten[3]=='B');
    assert(cs_title_replace_msbt_controller_glyphs(sameAction,4,rewritten,32,&used,&rev,false)==CS_GLYPH_CHANGED&&rev==xbox&&rewritten[3]=='B');
    auto nintendo=cs_title_prompts_begin(2);
    assert(cs_title_prompts_put(nintendo,0,"B",1,"B",1,"b.circle",8));
    assert(cs_title_prompts_put(nintendo,1,"A",1,"A",1,"a.circle",8));
    assert(cs_title_prompts_commit(nintendo));
    assert(cs_title_replace_controller_glyphs(sameAction,4,rewritten,32,&used,false)==CS_GLYPH_CHANGED&&used==4&&rewritten[2]==0xe001);
    assert(cs_title_replace_msbt_controller_glyphs(sameAction,4,rewritten,32,&used,&rev,false)==CS_GLYPH_CHANGED&&rev==nintendo&&rewritten[2]==0xe001);
    auto stock=cs_title_prompts_begin(2);
    assert(cs_title_prompts_put(stock,0,"A",1,"A",1,"a.circle",8));
    assert(cs_title_prompts_commit(stock));
    assert(cs_title_replace_controller_glyphs(sameAction,4,rewritten,32,&used,false)==CS_GLYPH_UNCHANGED);
    assert(cs_title_replace_msbt_controller_glyphs(sameAction,4,rewritten,32,&used,&rev,false)==CS_GLYPH_UNCHANGED&&rev==stock);
    auto touch=cs_title_prompts_begin(0);
    assert(cs_title_prompts_put(touch,0,"A",1,"A",1,nullptr,0));
    assert(cs_title_prompts_commit(touch));
    assert(cs_title_replace_controller_glyphs(sameAction,4,rewritten,32,&used,false)==CS_GLYPH_UNCHANGED);
    assert(cs_title_replace_msbt_controller_glyphs(sameAction,4,rewritten,32,&used,&rev,false)==CS_GLYPH_UNCHANGED&&rev==touch);
    // Seed the first valid snapshot before exercising concurrent rows.
    auto initial=cs_title_prompts_begin(1);
    assert(cs_title_prompts_put(initial,0,"a",1,"a",1,nullptr,0));
    assert(cs_title_prompts_put(initial,1,"b",1,"b",1,nullptr,0));
    assert(cs_title_prompts_commit(initial));
    std::atomic<bool> done{false};
    std::thread writer([&]{for(int i=0;i<500;++i){auto t=cs_title_prompts_begin(i%2+1);assert(t);assert(cs_title_prompts_put(t,0,"a",1,"a",1,nullptr,0));assert(cs_title_prompts_put(t,1,"b",1,"b",1,nullptr,0));assert(cs_title_prompts_commit(t));}done=true;});
    while(!done.load()){
        auto result=cs_title_prompts_copy(0,0,&info,text,32,title,32,symbol,32);assert(result==CS_PROMPT_OK);
        const auto version=info.revision;
        result=cs_title_prompts_copy(1,version,&info,text,32,title,32,symbol,32);
        assert(result==CS_PROMPT_OK||result==CS_PROMPT_STALE);
    }
    writer.join();
    {
        std::string huge(4096,'K');
        auto tx=cs_title_prompts_begin(1);
        assert(cs_title_prompts_put(tx,0,"K",1,huge.data(),huge.size(),nullptr,0));
        assert(cs_title_prompts_commit(tx));
        const uint16_t tooLong[]={0xe000,0xe000};
        rewritten[0]=0xaaaa;
        assert(cs_title_replace_controller_glyphs(tooLong,2,rewritten,32,&used,false)==CS_GLYPH_INVALID&&used==0&&rewritten[0]==0xaaaa);
        assert(cs_title_replace_msbt_controller_glyphs(tooLong,2,rewritten,32,&used,&rev,false)==CS_GLYPH_INVALID&&used==0&&rewritten[0]==0xaaaa);
    }
    cs_title_prompts_clear();
    assert(cs_title_prompts_copy(1,0,&info,text,32,title,32,symbol,32)==CS_PROMPT_OK&&!info.bound&&info.source==0);
}
