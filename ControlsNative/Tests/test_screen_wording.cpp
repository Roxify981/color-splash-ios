#include "CSTitlePromptRegistry.h"
#include <cassert>
#include <string>
#include <vector>
#include <iostream>
std::u16string run(const std::u16string& in,bool raw=false){
 std::vector<uint16_t> source(in.begin(),in.end());uint16_t out[4096];size_t written=0;uint64_t rev=0;
 const auto rc=raw?cs_title_replace_msbt_controller_glyphs(source.data(),source.size(),out,4096,&written,&rev,false):
 cs_title_replace_controller_glyphs(source.data(),source.size(),out,4096,&written,false);
 assert(rc==CS_GLYPH_CHANGED||rc==CS_GLYPH_UNCHANGED);
 return rc==CS_GLYPH_CHANGED?std::u16string(out,out+written):in;
}
int main(){
 assert(run(u"Look at the GamePad screen!")==u"Look at the GamePad screen!");
 cs_title_screen_device(1);assert(run(u"Look at the GamePad screen!")==u"Look at the iPad screen!");
 assert(run(u"gamepad screen and GAMEPAD SCREEN")==u"iPad screen and iPad screen");
 assert(run(u"OtherGamePad screen")==u"OtherGamePad screen");
 assert(run(u"GamePad screens")==u"GamePad screens");
 assert(run(u"GamePad controls")==u"GamePad controls");
 assert(run(u"GamePad screen.png")==u"GamePad screen.png");
 assert(run(u"path/GamePad screen")==u"path/GamePad screen");
 auto tok=cs_title_prompts_begin(1);assert(tok);
 assert(cs_title_prompts_put(tok,0,"J",1,"[J]",3,"",0));assert(cs_title_prompts_commit(tok));
 assert(run(u"\uE000 Check")==u"[J] Check");
 assert(run(u"\uE000 GamePad screen")==u"[J] iPad screen");
 std::u16string tag={0xe,1,2,28};tag+=u"GamePad screen";
 assert(run(tag,true)==tag);
 assert(run(tag+u" Gamepad screen",true)==tag+u" iPad screen");
 assert(run(tag+u" Gamepad screen",false)==tag+u" Gamepad screen");
 cs_title_screen_device(2);assert(run(u"GamePad screen")==u"iPhone screen");
 std::cout<<"PASS exact visible phrase, device idiom, touch independence, tag preservation, mapped J glyph and no unrelated words\n";
}
