"""Production-source-derived modifier truth table; no UIKit runtime needed.
Run with original ControlProfile.swift and candidate source paths.
Swift compile/device behavior remains a separate acceptance gate.
"""
import re,sys,pathlib,itertools
FLAGS={'alphaShift':1<<16,'shift':1<<17,'control':1<<18,'alternate':1<<19,'command':1<<20}
def extract(s):
    names=re.search(r'let all:UIKeyModifierFlags = \[(.*?)\]',s)[1]
    mask=sum(FLAGS[n.strip().lstrip('.')] for n in names.split(','))
    normalize='Self.normalizedModifiers(modifiers)==Self.modifierBits(key)' in s
    if normalize:
        assert 'flags & ~UInt(truncatingIfNeeded:UIKeyModifierFlags.alphaShift.rawValue)' in s
    def matches(savedHid,savedModifiers,keyHid,keyModifiers,characters):
        # Match expression uses HID and modifier masks only, no characters.
        assert 'hid==Int(key.keyCode.rawValue)' in s
        stored=savedModifiers & ~FLAGS['alphaShift'] if normalize else savedModifiers
        return savedHid==keyHid and stored==(keyModifiers & mask)
    return matches
old,new=(pathlib.Path(x).read_text() for x in sys.argv[1:3])
a,b=extract(old),extract(new)
assert a(13,0,13,0,'j') and not a(13,0,13,FLAGS['alphaShift'],'J')
# Exhaustively preserve exact Shift/Control/Option/Command chord identity.
keys=(13,82,44,55,57)
for h in keys:
    for savedBits in itertools.product((0,1),repeat=4):
        sm=sum(v*FLAGS[k] for v,k in zip(savedBits,('shift','control','alternate','command')))
        for eventBits in itertools.product((0,1),repeat=4):
            em=sum(v*FLAGS[k] for v,k in zip(eventBits,('shift','control','alternate','command')))
            for sCaps,eCaps in itertools.product((0,1),repeat=2):
                assert b(h,sm|sCaps*FLAGS['alphaShift'],h,em|eCaps*FLAGS['alphaShift'],'J') == (sm==em)
                assert not b(h,sm,h+1,em|eCaps*FLAGS['alphaShift'],'j')
assert 'canonicalChords(bindings[i].chords)' in new
assert 'chord?.withoutCapsLock' in new
assert 'canonicalChords(p.bindings[i].chords)' in new
assert 'Self(hid:hid,modifiers:Self.normalizedModifiers(modifiers),label:label)' in new
assert 'result.contains(where:{$0.hid==c.hid && $0.modifiers==c.modifiers})' in new
print('PASS: source-derived truth table, 5 HID keys x 16 stored x 16 event modifiers x four Caps combinations; old fails caps-on ordinary key; expected normalization anchors')
