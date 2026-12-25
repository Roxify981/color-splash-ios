#!/usr/bin/env python3
"""Compile the actual patched upstream drawn() function in an isolated test.
Usage: python3 test_battle_prompt_drawn.py PATH_TO_PATCHED_battle_marks.cpp
No native title files, assets, or guessed hook locations are needed."""
import pathlib
import subprocess
import sys
import tempfile

source = pathlib.Path(sys.argv[1]).read_text()
def between(start, end):
    return source[source.index(start):source.index(end, source.index(start))]

font = between('enum Font {', 'using Marks =')
glyphs = between('struct Glyph {', 'constexpr uint32_t kLongest')
render = between('std::u16string drawn(', '\n}\n}\n') + '\n}\n'
assert '[Circle]' in render and 'PAINTSPLASH_IOS_NATIVE_INPUT' in render
fixture = '''#include <string>
#include <cstdint>
#include <cassert>
namespace release { enum class Id {CS_JPN,CS_USA}; Id id(){return Id::CS_USA;} }
''' + font + glyphs + render + '''
int main() {
    assert(drawn("A",kRound)==u"\\ue000");
    assert(drawn("A",kBlock)==u"A");
    assert(drawn("[A]",kRound)==u"[A]");
    assert(drawn("[J]",kRound)==u"[J]");
    assert(drawn("\\u2715",kRound)==u"\\u00d7");
    assert(drawn("\\u25CB",kBlock)==u"\\u25CB");
    assert(drawn("\\u25A1",kBlock)==u"\\u25A1");
    assert(drawn("\\u25B3",kBlock)==u"\\u25B3");
#if defined(PAINTSPLASH_IOS_NATIVE_INPUT)
    assert(drawn("\\u25CB",kRound)==u"[Circle]");
    assert(drawn("\\u25A1",kRound)==u"[Square]");
    assert(drawn("\\u25B3",kRound)==u"[Triangle]");
#else
    assert(drawn("\\u25CB",kRound).empty());
    assert(drawn("\\u25A1",kRound).empty());
    assert(drawn("\\u25B3",kRound).empty());
#endif
    assert(drawn("",kBlock).empty());
}
'''
with tempfile.TemporaryDirectory() as d:
    root=pathlib.Path(d); cpp=root/'test.cpp'; cpp.write_text(fixture)
    for flags in ([], ['-DPAINTSPLASH_IOS_NATIVE_INPUT']):
        binary=root/'test'
        subprocess.run(['g++','-std=c++17','-Wall','-Wextra','-Werror','-Wno-missing-field-initializers',*flags,str(cpp),'-o',str(binary)],check=True)
        subprocess.run([str(binary)],check=True)
print('Exact patched battle draw function tests passed (iOS + unchanged non-iOS).')
