"""Build and execute actual ControlProfile.swift using a tiny UIKit-shaped stub.
Requires swiftc, not available in the current portable review sandbox.
Run: python3 test_caps_lock_swift.py ControlProfile.swift
"""
import sys,pathlib,tempfile,subprocess
source=pathlib.Path(sys.argv[1]).read_text().replace('import UIKit','import Foundation',1)
stub=r'''
import Foundation
public struct UIKeyModifierFlags: OptionSet {
    public let rawValue:UInt
    public init(rawValue:UInt) {self.rawValue=rawValue}
    public static let alphaShift=Self(rawValue:1<<16)
    public static let shift=Self(rawValue:1<<17)
    public static let control=Self(rawValue:1<<18)
    public static let alternate=Self(rawValue:1<<19)
    public static let command=Self(rawValue:1<<20)
}
public struct KeyCode {public let rawValue:Int}
public struct UIKey {
    public let keyCode:KeyCode
    public let modifierFlags:UIKeyModifierFlags
    public let characters:String
    public let charactersIgnoringModifiers:String
    init(_ hid:Int,_ flags:UIKeyModifierFlags=[],_ text:String="j") {
        keyCode=KeyCode(rawValue:hid);modifierFlags=flags;characters=text;charactersIgnoringModifiers="j"
    }
}
'''
test=r'''
@main struct Check {
    @MainActor static func main() throws {
        let defaults=ControlProfile.defaults
        assert(defaults.keyboardMask(UIKey(13)) == PadAction.a.mask)
        assert(defaults.keyboardMask(UIKey(13,[.alphaShift],"J")) == PadAction.a.mask)
        assert(defaults.keyboardMask(UIKey(82,[.alphaShift])) == PadAction.up.mask)
        let modifiers:[UIKeyModifierFlags] = [.shift,.control,.alternate,.command]
        for modifier in modifiers {
            assert(defaults.keyboardMask(UIKey(13,modifier))==0)
            var profile=ControlProfile.defaults
            let captured=UIKey(13,modifier.union(.alphaShift),"J")
            profile.bind(.a,key:captured)
            assert(profile.keyboardMask(UIKey(13,modifier))==PadAction.a.mask)
            assert(profile.keyboardMask(captured)==PadAction.a.mask)
            assert(profile.keyboardMask(UIKey(13))==0)
        }
        // Decode an actual legacy profile with Caps Lock persisted, duplicate
        // canonical chord and deliberate Shift preserved; load migration is tested.
        var root=try JSONSerialization.jsonObject(with: JSONEncoder().encode(defaults)) as! [String:Any]
        var rows=root["bindings"] as! [[String:Any]]
        rows[0]["keyboard"]=[["hid":13,"modifiers":UIKeyModifierFlags.alphaShift.rawValue,"label":"J"],["hid":13,"modifiers":0,"label":"j"],["hid":13,"modifiers":UIKeyModifierFlags.shift.rawValue|UIKeyModifierFlags.alphaShift.rawValue,"label":"Shift+J"]]
        root["bindings"]=rows
        let legacy=try JSONDecoder().decode(ControlProfile.self,from:JSONSerialization.data(withJSONObject:root))
        var p=legacy.validOrDefault()
        assert(p.bindings[0].chords.count==2)
        assert(p.bindings[0].chords.map {$0.modifiers}==[0,UIKeyModifierFlags.shift.rawValue])
        assert(p.keyboardMask(UIKey(13))==PadAction.a.mask)
        assert(p.keyboardMask(UIKey(13,[.alphaShift]))==PadAction.a.mask)
        p.bind(.a,key:UIKey(13,[.alphaShift],"J"),append:true)
        assert(p.bindings[0].chords.count==2)
        print("PASS: actual Swift profile binding, caps-invariant HID match, real modifier retention, load migration and remap dedup")
    }
}
'''
with tempfile.TemporaryDirectory() as d:
 p=pathlib.Path(d)/'test.swift'; p.write_text(stub+source+"\n"+test)
 exe=pathlib.Path(d)/'check'
 subprocess.run(['swiftc','-parse-as-library',str(p),'-o',str(exe)],check=True)
 subprocess.run([str(exe)],check=True)
