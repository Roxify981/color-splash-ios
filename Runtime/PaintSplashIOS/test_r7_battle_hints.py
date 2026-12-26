#!/usr/bin/env python3
"""Extract production pure policy and check its routing anchors. Input path unchanged."""
from pathlib import Path
import subprocess,sys,tempfile
s=Path(sys.argv[1]).read_text()
code=s[s.index("std::string compactBattleMark("):s.index("#endif\nstd::u16string drawn(")]
test=r'''
int main(){
 for(bool l:{false,true})for(bool b:{false,true})for(bool h:{false,true})
   assert(suppressBattleHint(l,b,h)==(l&&b&&!h));
 assert(compactBattleMark("[Directional Buttons (Up)]")=="\u2191");
 assert(compactBattleMark("[ZR Button]")=="[ZR]");
 assert(compactBattleMark("[J]")=="[J]");
 assert(compactBattleMark("[Custom Button]")=="[Custom Button]");
 std::cout<<"PASS scoped battle-only default-off gating and compact marks\n";
}
'''
assert "if(suppressBattleHint(label!=nullptr,inBattle,cs_ios_battle_hints_enabled()))return;" in s
assert "return inBattle?compactBattleMark(g_marks[button]):g_marks[button]" in s
assert "cs_title_replace_controller_glyphs(source.data()" in s
assert "if(hints!=previousHints){previousHints=hints;g_stale=true;}" in s
with tempfile.TemporaryDirectory() as d:
 p=Path(d)/"test.cpp";p.write_text("#include <string>\n#include <cassert>\n#include <iostream>\n#include <utility>\n"+code+test)
 exe=Path(d)/"test"
 subprocess.run(["c++","-std=c++17","-Wall","-Wextra","-Werror",str(p),"-o",str(exe)],check=True)
 subprocess.run([str(exe)],check=True)
