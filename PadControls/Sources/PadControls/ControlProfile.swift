import UIKit

/// Stable IDs for this host's logical controls, NOT console button-mask values.
/// Four digital directions for each stick can be converted to normalized axis vectors in the adapter.
public enum PadAction: Int, CaseIterable, Hashable {
    case a,b,x,y,l,r,zl,zr,plus,minus,up,down,left,right,lsUp,lsDown,lsLeft,lsRight,rsUp,rsDown,rsLeft,rsRight,lsClick,rsClick,cursorUp,cursorDown,cursorLeft,cursorRight,cursorTap
    public var mask: UInt32 { 1 << UInt32(rawValue) }
    public var title: String {
        ["A","B","X","Y","L","R","ZL","ZR","+","−","↑","↓","←","→","L↑","L↓","L←","L→","R↑","R↓","R←","R→","L3","R3","Cursor ↑","Cursor ↓","Cursor ←","Cursor →","Tap / hold"][rawValue]
    }
}
public struct KeyboardChord: Codable, Equatable {
    public var hid: Int
    public var modifiers: UInt
    public var label: String
    @MainActor public init(key:UIKey) {
        hid = Int(key.keyCode.rawValue)
        modifiers = Self.modifierBits(key)
        let names = [40:"Enter",41:"Esc",42:"Backspace",43:"Tab",44:"Space",79:"→",80:"←",81:"↓",82:"↑",224:"Ctrl",225:"Shift",226:"Opt",227:"Cmd",228:"Ctrl R",229:"Shift R",230:"Opt R",231:"Cmd R"]
        let shown = key.characters
        let raw = shown.isEmpty || shown.unicodeScalars.contains(where: { CharacterSet.controlCharacters.contains($0) }) ? key.charactersIgnoringModifiers : shown
        let text = names[hid] ?? (raw.isEmpty || raw.unicodeScalars.contains(where: {CharacterSet.controlCharacters.contains($0)}) ? "HID \(hid)" : raw)
        var prefix = ""
        if key.modifierFlags.contains(.control) && hid != 224 && hid != 228 {prefix += "Ctrl+"}
        if key.modifierFlags.contains(.alternate) && hid != 226 && hid != 230 {prefix += "Opt+"}
        if key.modifierFlags.contains(.command) && hid != 227 && hid != 231 {prefix += "Cmd+"}
        if key.modifierFlags.contains(.shift) && shown == key.charactersIgnoringModifiers && hid != 225 && hid != 229 {prefix += "Shift+"}
        label = prefix + text
    }
    init(hid:Int,modifiers:UInt,label:String) {self.hid=hid;self.modifiers=modifiers;self.label=label}
    @MainActor static func modifierBits(_ k:UIKey)->UInt {
        let all:UIKeyModifierFlags = [.shift,.control,.alternate,.command]
        return UInt(truncatingIfNeeded:k.modifierFlags.intersection(all).rawValue)
    }
    // Caps Lock is a toggle state, never part of a gameplay binding chord.
    // Normalize old profiles captured when Caps Lock was on as well.
    static func normalizedModifiers(_ flags:UInt)->UInt {
        flags & ~UInt(truncatingIfNeeded:UIKeyModifierFlags.alphaShift.rawValue)
    }
    var withoutCapsLock:Self {
        Self(hid:hid,modifiers:Self.normalizedModifiers(modifiers),label:label)
    }
    public var isModifier:Bool {(224...231).contains(hid)}
    @MainActor public func matches(_ key:UIKey)->Bool {hid==Int(key.keyCode.rawValue) && Self.normalizedModifiers(modifiers)==Self.modifierBits(key)}
}
public struct ControlBinding: Codable, Equatable {
    public var action: Int
    public var hid: Int?
    public var keyName: String
    public var nx,ny,diameter: Double
    public var visible: Bool
    public var keyboard: [KeyboardChord]? = nil
    public var chords: [KeyboardChord] {
        keyboard ?? (hid.map { [KeyboardChord(hid:$0,modifiers:0,label:keyName)] } ?? [])
    }
}
public struct ControlProfile: Codable {
    public private(set) var version: Int = 1
    public private(set) var bindings: [ControlBinding]
    public static var defaults: Self {
        let keys:[Int?] = [13,14,12,24,20,8,29,27,40,42,82,81,80,79,26,22,4,7,28,11,10,17,9,25,nil,nil,nil,nil,nil]
        let labels = ["J","K","I","U","Q","E","Z","X","↵","⌫","↑","↓","←","→","W","S","A","D","Y","H","G","N","F","V","","","","",""]
        let coords = [(0.92,0.66),(0.85,0.84),(0.85,0.49),(0.78,0.66),(0.12,0.12),(0.88,0.12),(0.22,0.12),(0.78,0.12),(0.56,0.13),(0.44,0.13),(0.32,0.63),(0.32,0.90),(0.26,0.76),(0.38,0.76),(0.13,0.51),(0.13,0.86),(0.05,0.69),(0.21,0.69),(0.60,0.52),(0.60,0.84),(0.54,0.68),(0.66,0.68),(0.41,0.45),(0.68,0.45),(0.05,0.2),(0.05,0.8),(0.03,0.50),(0.20,0.50),(0.92,0.18)]
        return Self(bindings:PadAction.allCases.map { a in let i = a.rawValue
            return .init(action:i, hid:keys[i], keyName:labels[i], nx:coords[i].0, ny:coords[i].1, diameter:48, visible:i<4 || (14...17).contains(i))
        })
    }
    @MainActor public mutating func bind(_ action:PadAction, key:UIKey?, append:Bool = false) {
        bind(action,chord:key.map{KeyboardChord(key:$0)},append:append)
    }
    private static func canonicalChords(_ chords:[KeyboardChord])->[KeyboardChord] {
        var result:[KeyboardChord] = []
        for chord in chords {
            let c=chord.withoutCapsLock
            if !result.contains(where:{$0.hid==c.hid && $0.modifiers==c.modifiers}) {result.append(c)}
        }
        return result
    }
    public mutating func bind(_ action:PadAction,chord:KeyboardChord?,append:Bool = false) {
        let i=action.rawValue
        var keys=append ? Self.canonicalChords(bindings[i].chords) : []
        if let c=chord?.withoutCapsLock, !keys.contains(where:{$0.hid==c.hid && $0.modifiers==c.modifiers}) {keys.append(c)}
        bindings[i].keyboard=keys
        bindings[i].hid=keys.first?.hid
        bindings[i].keyName=keys.first?.label ?? ""
    }
    @MainActor public func keyboardMask(_ key:UIKey)->UInt32 {
        bindings.reduce(0){ m,b in
            guard let a=PadAction(rawValue:b.action), b.chords.contains(where:{$0.matches(key)}) else {return m}
            return m | a.mask
        }
    }
    public mutating func move(_ action:PadAction, nx:Double, ny:Double) {
        guard nx.isFinite && ny.isFinite else { return }
        bindings[action.rawValue].nx = min(1,max(0,nx)); bindings[action.rawValue].ny = min(1,max(0,ny))
    }
    public mutating func resize(_ action:PadAction, diameter:Double) {
        if diameter.isFinite { bindings[action.rawValue].diameter = min(96,max(44,diameter)) }
    }
    public mutating func show(_ action:PadAction, visible:Bool) { bindings[action.rawValue].visible = visible }
    /// Paint Splash battle prompts expect ASCII controller mark names in this order.
    /// Brackets prevent a one-letter keyboard name being interpreted as a controller glyph.
    public var battleMarkNames: String {
        let order: [PadAction] = [.a,.b,.x,.y,.l,.r,.zl,.zr,.minus,.plus,.lsClick,.rsClick,.up,.down,.left,.right]
        let p = validOrDefault()
        return order.map { p.bindings[$0.rawValue].chords.first.map { Self.paintKeyboardMark($0) } ?? "" }.joined(separator:",")
    }
    public static func paintKeyboardMark(_ c:KeyboardChord)->String {
        // Paint Splash's current mark text parser recognizes ASCII and a few symbols.
        // Keep native prompt exact, even when title renderer requires a fallback.
        let label=c.label.replacingOccurrences(of:",",with:"Comma")
            .replacingOccurrences(of:"←",with:"Left").replacingOccurrences(of:"→",with:"Right")
            .replacingOccurrences(of:"↑",with:"Up").replacingOccurrences(of:"↓",with:"Down")
            .replacingOccurrences(of:"↵",with:"Enter").replacingOccurrences(of:"⌫",with:"Backspace")
        let good = label.utf8.allSatisfy { $0 >= 32 && $0 <= 126 && $0 != 44 }
        return good && !label.isEmpty ? "[" + label + "]" : "[HID \(c.hid)]"
    }
    func validOrDefault() -> Self {
        guard version == 1, bindings.count==24 || bindings.count==PadAction.allCases.count else {return .defaults}
        var p=self
        if p.bindings.count==24 {p.bindings.append(contentsOf:Self.defaults.bindings.dropFirst(24))}
        for (i,b) in p.bindings.enumerated() {
            guard b.action == i,b.nx.isFinite,b.ny.isFinite,b.diameter.isFinite,
                  (0...1).contains(b.nx),(0...1).contains(b.ny),(44...96).contains(b.diameter) else {return .defaults}
        }
        for i in p.bindings.indices where p.bindings[i].keyboard != nil {
            let keys=Self.canonicalChords(p.bindings[i].chords)
            p.bindings[i].keyboard=keys
            p.bindings[i].hid=keys.first?.hid
            p.bindings[i].keyName=keys.first?.label ?? ""
        }
        return p
    }
    public static func load(from defaults:UserDefaults = .standard, key:String = "PadControlProfile.v1") -> Self {
        guard let d = defaults.data(forKey:key), let p = try? JSONDecoder().decode(Self.self,from:d) else {return .defaults}
        return p.validOrDefault()
    }
    public func save(to defaults:UserDefaults = .standard,key:String = "PadControlProfile.v1") {
        if let d = try? JSONEncoder().encode(self) { defaults.set(d,forKey:key) }
    }
}
