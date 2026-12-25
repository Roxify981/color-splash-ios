import UIKit
@preconcurrency import GameController

public struct InputPrompt: Equatable {
    public var text:String
    public var symbolName:String?
    public var titleMark:String
    public init(text:String,symbolName:String? = nil,titleMark:String? = nil) {
        self.text=text; self.symbolName=symbolName; self.titleMark=titleMark ?? text
    }
    @MainActor public var image:UIImage? {symbolName.flatMap {UIImage(systemName:$0)}}
}
public enum PromptInput:Equatable {case touch,keyboard,controller}
public struct PadAxes:Equatable {
    public var lx:Float=0,ly:Float=0,rx:Float=0,ry:Float=0
    public init(){}
    fileprivate mutating func normalize() {
        let left=sqrt(lx*lx+ly*ly),right=sqrt(rx*rx+ry*ry)
        if left>1 {lx/=left;ly/=left}
        if right>1 {rx/=right;ry/=right}
    }
}
public struct ControllerDeviceSummary: Equatable {
    public let sessionID:UUID
    public let name:String
    public let model:String
}

/// Uses the live Game Controller profile, not a fixed list of accepted buttons.
/// Digital guest actions can be assigned to any exposed button, pad direction or axis direction.
@MainActor final class ControllerMapper:NSObject {
    private struct Binding:Codable,Equatable {var action:Int;var token:String}
    private struct Source {
        var token:String
        var prompt:InputPrompt
        var value:()->Float
    }
    private final class Device {
        let sessionID:UUID
        let controller:GCController
        let type:String
        let sources:[Source]
        var active=Set<String>()
        var blocked=Set<String>()
        var mask:UInt32=0
        var axes=PadAxes()
        init(_ c:GCController,type:String,sources:[Source],sessionID:UUID) {
            controller=c;self.type=type;self.sources=sources;self.sessionID=sessionID
        }
    }
    private var devices=[ObjectIdentifier:Device]()
    private var order=[ObjectIdentifier]()
    private var map=[String:[Binding]]()
    private var activeDevice:ObjectIdentifier?
    private var capture:(action:PadAction,append:Bool,target:ObjectIdentifier?,authorize:()->Bool,done:(InputPrompt)->Void)?
    var onMask:((UInt32)->Void)?
    var onAxes:((PadAxes)->Void)?
    var onDisconnect:(()->Void)?
    var onCaptureCancelled:(()->Void)?
    var onActivity:(()->Void)?
    var onDevices:(()->Void)?
    var enabled=true
    private let store="PadControllerBindings.v1"
    private var customizationToken:NSObjectProtocol?
    init(loadDefaults:Bool = true) {
        if loadDefaults,let d=UserDefaults.standard.data(forKey:store),let b=try? JSONDecoder().decode([String:[Binding]].self,from:d){map=b}
        super.init()
        let nc=NotificationCenter.default
        nc.addObserver(self,selector:#selector(joined(_:)),name:.GCControllerDidConnect,object:nil)
        nc.addObserver(self,selector:#selector(left(_:)),name:.GCControllerDidDisconnect,object:nil)
        // Apple introduced this notification in iOS/iPadOS 16. The
        // deployment target is 15; older systems still support profile events
        // and persisted in-game remaps via the regular controller APIs.
        if #available(iOS 16.0, *) {
            customizationToken=nc.addObserver(forName:.GCControllerUserCustomizationsDidChange,object:nil,queue:.main){[weak self] note in
                MainActor.assumeIsolated { self?.systemRemapped(note) }
            }
        }
        for c in GCController.controllers() {attach(c)}
    }
    deinit {
        NotificationCenter.default.removeObserver(self)
        if let token=customizationToken {NotificationCenter.default.removeObserver(token)}
        for d in devices.values {Self.setElementHandlers(d.controller,nil)}
    }
    var hasController:Bool {!devices.isEmpty}
    var activeController:GCController? {(activeDevice ?? order.first).flatMap{devices[$0]?.controller}}
    var connectedDevices:[ControllerDeviceSummary] {
        order.compactMap {id in devices[id].map {d in
            ControllerDeviceSummary(sessionID:d.sessionID,name:d.controller.vendorName ?? d.controller.productCategory,model:d.controller.productCategory)
        }}
    }
    private func deviceID(for session:UUID)->ObjectIdentifier? {
        order.first(where:{devices[$0]?.sessionID==session})
    }
    func selectController(_ session:UUID)->Bool {
        guard let id=deviceID(for:session) else{return false}
        activeDevice=id;return true
    }
    private func resolvedDevice(_ session:UUID?)->ObjectIdentifier? {
        // A stale explicit edit target must not silently fall back to some
        // other controller. Nil is reserved for last-active gameplay lookup.
        if let session=session {return deviceID(for:session)}
        return activeDevice ?? order.first
    }
    private func storeBindings() { if let d=try? JSONEncoder().encode(map) {UserDefaults.standard.set(d,forKey:store)} }
    private enum PromptFamily:Equatable {case playStation,xbox,nintendo,generic}
    private static func promptFamily(_ category:String,_ vendor:String?)->PromptFamily {
        // Product category is normally authoritative; vendor is a fallback for
        // profiles which expose a generic category but a recognizable device name.
        for s in [category.lowercased(),(vendor ?? "").lowercased()] {
            if s.contains("playstation") || s.contains("dualshock") || s.contains("dualsense") {return .playStation}
            if s.contains("xbox") || s.contains("x-box") {return .xbox}
            if s.contains("nintendo") || s.contains("joy-con") || s.contains("joycon") || s.contains("switch pro") {return .nintendo}
        }
        return .generic
    }
    private static func makeSource(_ name:String,_ e:GCControllerElement,_ family:PromptFamily,token:String, value:@escaping()->Float)->Source {
        let localized=e.localizedName ?? name
        let words=localized.lowercased().split(whereSeparator: {!$0.isLetter && !$0.isNumber}).map(String.init)
        let actualSymbol=e.sfSymbolsName?.lowercased()
        let symbolPrefix=actualSymbol?.split(separator:".").first.map(String.init)
        var text=localized
        var mark:String? = nil
        var symbol=e.sfSymbolsName
        // Keep the OS's real remapped button symbol/name authoritative. Only
        // face-button sources receive these fallbacks: a d-pad "cross" must
        // never accidentally become the PlayStation X icon.
        let namedFace:[String:String]=[GCInputButtonA:"A",GCInputButtonB:"B",GCInputButtonX:"X",GCInputButtonY:"Y"]
        let face=namedFace[name]
        if token.hasPrefix("b|"), family == .playStation {
            let shapes:[String:(String,String)]=[
                "cross":("✕","xmark.circle"),"circle":("○","circle.circle"),
                "square":("□","square.circle"),"triangle":("△","triangle.circle")]
            let explicit:String?
            switch symbolPrefix {
            case "xmark": explicit="cross"
            case "circle": explicit="circle"
            case "square": explicit="square"
            case "triangle": explicit="triangle"
            default: explicit=nil
            }
            let labeled=words.first(where:{shapes[$0] != nil})
            let fallback:[String:String]=["A":"cross","B":"circle","X":"square","Y":"triangle"]
            let chosen=explicit ?? labeled ?? (actualSymbol == nil ? face.flatMap{fallback[$0]} : nil)
            if let chosen=chosen,let shape=shapes[chosen] {
                text=shape.0; mark=shape.0
                if symbol == nil {symbol=shape.1}
            }
        } else if token.hasPrefix("b|"), family == .xbox || family == .nintendo {
            // SF Symbols use the physical button letter, which may differ from
            // the action or from the profile's generic name after OS remapping.
            let letters=Set(["a","b","x","y"])
            let explicit=symbolPrefix.flatMap{letters.contains($0) ? $0.uppercased():nil}
            let labeled=words.count == 1 || (words.count == 2 && words.contains("button")) ? words.first(where:{letters.contains($0)})?.uppercased():nil
            if let letter=explicit ?? labeled ?? (actualSymbol == nil ? face:nil) {
                text=letter
                // Nintendo uses the title's native face-button glyph parser;
                // Xbox uses a distinguishable keycap letter in the title font.
                // UIKit can additionally display the actual controller symbol.
                mark=family == .nintendo ? letter:"["+letter+"]"
                if symbol == nil {symbol=letter.lowercased()+".circle"}
            }
        }
        // Standard abbreviated shoulder/trigger/menu labels, only when the OS
        // supplied no more informative physical symbol or local button label.
        if mark == nil,token.hasPrefix("b|"),actualSymbol == nil,localized == name {
            let shoulders:[String:String]
            switch family {
            case .playStation: shoulders=[GCInputLeftShoulder:"L1",GCInputRightShoulder:"R1",GCInputLeftTrigger:"L2",GCInputRightTrigger:"R2",GCInputButtonMenu:"Options",GCInputButtonOptions:"Share"]
            case .xbox: shoulders=[GCInputLeftShoulder:"LB",GCInputRightShoulder:"RB",GCInputLeftTrigger:"LT",GCInputRightTrigger:"RT",GCInputButtonMenu:"Menu",GCInputButtonOptions:"View"]
            case .nintendo: shoulders=[GCInputLeftShoulder:"L",GCInputRightShoulder:"R",GCInputLeftTrigger:"ZL",GCInputRightTrigger:"ZR",GCInputButtonMenu:"+",GCInputButtonOptions:"-"]
            case .generic: shoulders=[:]
            }
            if let label=shoulders[name] {text=label;mark="["+label+"]"}
        }
        if mark == nil {
            let clean=text.utf8.allSatisfy {$0>=32 && $0<=126 && $0 != 44}
            mark=clean ? "["+text+"]" : "["+name.filter {$0.isASCII && $0 != ","}+"]"
        }
        return Source(token:token,prompt:.init(text:text,symbolName:symbol,titleMark:mark),value:value)
    }
    private static func discover(_ c:GCController)->[Source] {
        let p=c.physicalInputProfile
        let family=promptFamily(c.productCategory,c.vendorName)
        var result=[Source]()
        // All named profile buttons, including vendor-specific/paddles/touchpad clicks.
        for name in p.buttons.keys.sorted() {
            guard let e=p.buttons[name] else {continue}
            result.append(makeSource(name,e,family,token:"b|"+name){e.value})
        }
        // Named directional pads/sticks contain four directional button subelements.
        for name in p.dpads.keys.sorted() {
            guard let d=p.dpads[name] else {continue}
            let dirs:[(String,GCControllerButtonInput)] = [("up",d.up),("down",d.down),("left",d.left),("right",d.right)]
            for (dir,e) in dirs {result.append(makeSource(name+" "+dir,e,family,token:"d|"+name+"|"+dir){e.value})}
        }
        // Non-pad accessibility/other axes can be assigned independently by sign.
        for name in p.axes.keys.sorted() {
            guard let e=p.axes[name] else {continue}
            let signs:[(String,Float)]=[("+",1),("-", -1)]
            for (sign,mult) in signs {
                result.append(makeSource(name+" "+sign,e,family,token:"x|"+name+"|"+sign){e.value*mult})
            }
        }
        return result
    }
    private static func usual(_ sources:[Source])->[Binding] {
        let values:[(PadAction,String)] = [
            (.a,"b|"+GCInputButtonA),(.b,"b|"+GCInputButtonB),(.x,"b|"+GCInputButtonX),(.y,"b|"+GCInputButtonY),
            (.l,"b|"+GCInputLeftShoulder),(.r,"b|"+GCInputRightShoulder),(.zl,"b|"+GCInputLeftTrigger),(.zr,"b|"+GCInputRightTrigger),
            (.plus,"b|"+GCInputButtonMenu),(.minus,"b|"+GCInputButtonOptions),
            (.lsClick,"b|"+GCInputLeftThumbstickButton),(.rsClick,"b|"+GCInputRightThumbstickButton),
            (.up,"d|"+GCInputDirectionPad+"|up"),(.down,"d|"+GCInputDirectionPad+"|down"),
            (.left,"d|"+GCInputDirectionPad+"|left"),(.right,"d|"+GCInputDirectionPad+"|right"),
            (.lsUp,"d|"+GCInputLeftThumbstick+"|up"),(.lsDown,"d|"+GCInputLeftThumbstick+"|down"),
            (.lsLeft,"d|"+GCInputLeftThumbstick+"|left"),(.lsRight,"d|"+GCInputLeftThumbstick+"|right"),
            (.rsUp,"d|"+GCInputRightThumbstick+"|up"),(.rsDown,"d|"+GCInputRightThumbstick+"|down"),
            (.rsLeft,"d|"+GCInputRightThumbstick+"|left"),(.rsRight,"d|"+GCInputRightThumbstick+"|right")]
        let available=Set(sources.map{$0.token})
        return values.compactMap{available.contains($0.1) ? Binding(action:$0.0.rawValue,token:$0.1):nil}
    }
    @objc private func joined(_ n:Notification) {if let c=n.object as? GCController {attach(c)}}
    @objc private func left(_ n:Notification) {
        guard let c=n.object as? GCController else {return};let id=ObjectIdentifier(c)
        guard devices[id] != nil else{return}
        let cancels=capture.map { $0.target==id || ($0.target==nil && devices.count==1) } ?? false
        if cancels {capture=nil}
        devices.removeValue(forKey:id);order.removeAll{$0==id}
        Self.setElementHandlers(c,nil)
        if activeDevice==id {activeDevice=order.first}
        emit();onDisconnect?();onDevices?()
        if cancels {onCaptureCancelled?()}
    }
    private func systemRemapped(_ n:Notification){
        // Apple sends the adjusted GCController as the notification object.
        // Refresh its actual symbols/names, retaining the edit session UUID
        // and deterministic connection order; no synthetic disconnect/reconnect.
        let changed=(n.object as? GCController).map(ObjectIdentifier.init)
        let previousOrder=order
        for id in previousOrder where changed==nil || changed==id {
            guard let prior=devices[id] else{continue}
            devices.removeValue(forKey:id);order.removeAll{$0==id}
            attach(prior.controller,sessionID:prior.sessionID,notify:false)
        }
        order=previousOrder.filter{devices[$0] != nil}
        emit();onDevices?()
    }
    private func attach(_ c:GCController,sessionID:UUID=UUID(),notify:Bool=true) {
        let id=ObjectIdentifier(c);guard devices[id]==nil else{return}
        let sources=Self.discover(c),type=c.productCategory+"|"+(c.vendorName ?? "")+"|"+sources.map{$0.token}.joined(separator:";")
        let d=Device(c,type:type,sources:sources,sessionID:sessionID);devices[id]=d;order.append(id)
        if activeDevice==nil {activeDevice=id}
        if map[type]==nil {map[type]=Self.usual(sources)}
        c.handlerQueue=DispatchQueue.main
        d.active=Set(sources.filter{$0.value()>=0.55}.map{$0.token})
        d.blocked=Set(sources.filter{$0.value()>0.15}.map{$0.token})
        Self.setElementHandlers(c) { [weak self,weak c] in
            // GameController explicitly uses its configured main queue.
            // Synchronous handling preserves real press/release edges.
            MainActor.assumeIsolated { if let c=c { self?.changed(c) } }
        }
        if notify {emit();onDevices?()}
    }
    /// GCPhysicalInputProfile is available on iOS 14, but its aggregate
    /// callback was added in iOS 16. On iOS 15 observe the same discoverable
    /// buttons, axes and pads through their original per-element callbacks.
    /// A nil callback removes precisely the handler family installed at attach.
    private nonisolated static func setElementHandlers(_ controller:GCController,_ update:(()->Void)?) {
        let profile=controller.physicalInputProfile
        if #available(iOS 16.0, *) {
            if let update=update {profile.valueDidChangeHandler={_,_ in update()}}
            else {profile.valueDidChangeHandler=nil}
            return
        }
        // Deduplicate named aliases; some profiles expose pad children in
        // both the pad and independent button/axis dictionaries.
        var buttons:[ObjectIdentifier:GCControllerButtonInput]=[:]
        var axes:[ObjectIdentifier:GCControllerAxisInput]=[:]
        var pads:[ObjectIdentifier:GCControllerDirectionPad]=[:]
        for e in profile.buttons.values {buttons[ObjectIdentifier(e)]=e}
        for e in profile.axes.values {axes[ObjectIdentifier(e)]=e}
        for d in profile.dpads.values {
            pads[ObjectIdentifier(d)]=d
            for e in [d.up,d.down,d.left,d.right] {buttons[ObjectIdentifier(e)]=e}
            for e in [d.xAxis,d.yAxis] {axes[ObjectIdentifier(e)]=e}
        }
        if let update=update {
            for e in buttons.values {e.valueChangedHandler={_,_,_ in update()}}
            for e in axes.values {e.valueChangedHandler={_,_ in update()}}
            for d in pads.values {d.valueChangedHandler={_,_,_ in update()}}
        } else {
            for e in buttons.values {e.valueChangedHandler=nil}
            for e in axes.values {e.valueChangedHandler=nil}
            for d in pads.values {d.valueChangedHandler=nil}
        }
    }
    func reset() {
        for d in devices.values {d.mask=0;d.axes=PadAxes();d.blocked.formUnion(d.sources.filter{$0.value()>0.15}.map{$0.token})}
        emit()
    }
    func setEnabled(_ enabled:Bool) { self.enabled=enabled; reset() }
    private func changed(_ c:GCController) {
        let id=ObjectIdentifier(c);guard let d=devices[id] else{return}
        let previous=d.active, now=Set(d.sources.filter{ $0.value() >= (previous.contains($0.token) ? 0.35:0.55)}.map{$0.token})
        d.active=now;d.blocked.formIntersection(Set(d.sources.filter{$0.value()>0.15}.map{$0.token}))
        let rising=now.subtracting(previous)
        // Capture only a newly pressed real event. Preserve user-added binding order;
        // if multiple aliases rise together, favor buttons, then d-pad, then raw axes.
        if let cap=capture,(cap.target==nil || cap.target==id),let source=d.sources.first(where:{rising.contains($0.token)}) {
            guard cap.authorize() else {capture=nil;reset();return}
            var bs=map[d.type] ?? []
            if !cap.append {bs.removeAll{$0.action==cap.action.rawValue}}
            let new=Binding(action:cap.action.rawValue,token:source.token)
            if !bs.contains(new){bs.append(new)}
            map[d.type]=bs;storeBindings();capture=nil;activeDevice=id;reset();cap.done(source.prompt);onActivity?();return
        }
        if !rising.isEmpty {activeDevice=id;onActivity?()}
        let ready=now.subtracting(d.blocked)
        d.mask=0;d.axes=PadAxes()
        if enabled {
            var magnitude=[PadAction:Float]()
            for b in map[d.type] ?? [] {
                guard !d.blocked.contains(b.token),let a=PadAction(rawValue:b.action),let source=d.sources.first(where:{$0.token==b.token}) else{continue}
                if (PadAction.lsUp.rawValue...PadAction.rsRight.rawValue).contains(a.rawValue) {
                    // Preserve live controller stick magnitude, including when an axis is remapped.
                    let raw=source.value()
                    let t=raw.isFinite ? min(1,max(0,(raw-0.15)/0.85)) : 0
                    magnitude[a]=max(magnitude[a] ?? 0,t)
                } else if ready.contains(b.token) {d.mask |= a.mask}
            }
            func v(_ a:PadAction)->Float {magnitude[a] ?? 0}
            d.axes.lx=v(.lsRight)-v(.lsLeft);d.axes.ly=v(.lsUp)-v(.lsDown)
            d.axes.rx=v(.rsRight)-v(.rsLeft);d.axes.ry=v(.rsUp)-v(.rsDown);d.axes.normalize()
        }
        emit()
    }
    private func emit(){
        onMask?(devices.values.reduce(0){$0 | $1.mask})
        var merged=PadAxes()
        // Stable connection order gives deterministic tie-breaking.
        for id in order {guard let a=devices[id]?.axes else{continue}
            if a.lx*a.lx+a.ly*a.ly>merged.lx*merged.lx+merged.ly*merged.ly {merged.lx=a.lx;merged.ly=a.ly}
            if a.rx*a.rx+a.ry*a.ry>merged.rx*merged.rx+merged.ry*merged.ry {merged.rx=a.rx;merged.ry=a.ry}
        }
        onAxes?(merged)
    }
    @discardableResult func beginCapture(_ action:PadAction,append:Bool,session:UUID?=nil,
        authorize:@escaping()->Bool,done:@escaping(InputPrompt)->Void)->Bool {
        guard !devices.isEmpty else{return false}
        let target=session.flatMap{deviceID(for:$0)}
        guard session==nil || target != nil else{return false}
        capture=(action,append,target,authorize,done);reset();return true
    }
    func cancelCapture(){capture=nil}
    @discardableResult func clear(_ action:PadAction,session:UUID?=nil)->Bool {
        guard let id=resolvedDevice(session),let d=devices[id] else{return false}
        map[d.type]?.removeAll{$0.action==action.rawValue};storeBindings();reset();onActivity?();return true
    }
    func prompts(for action:PadAction,session:UUID?=nil)->[InputPrompt] {
        guard let id=resolvedDevice(session),let d=devices[id] else{return []}
        return (map[d.type] ?? []).filter{$0.action==action.rawValue}.compactMap { b in d.sources.first{$0.token==b.token}?.prompt }
    }
}
