import UIKit
import GameController
import PadInputState

/// Install above the GamePad view. Use only on the main thread.
@MainActor public final class ControlOverlay: UIView {
    public var onMaskChanged: ((UInt32) -> Void)?
    public var onAxesChanged: ((PadAxes)->Void)?
    public var onVirtualPointerCancelled:(()->Void)?
    // The native bridge gates and clears mapped latches independently of real stylus.
    public var onGameplayInputEnabled:((Bool)->Void)?
    public var onProfileChanged: ((ControlProfile) -> Void)?
    public var onPromptsChanged: ((PromptInput,[PadAction:InputPrompt]) -> Void)?
    public var onKeyboardConnectionChanged: ((Bool)->Void)?
    public var onHardwareConnectionChanged: ((Bool)->Void)?
    public var onHardwareCaptureCancelled:(()->Void)?
    private var keyCapture:(action:PadAction,append:Bool,authorize:()->Bool,done:(InputPrompt)->Void)?
    private var pendingModifier:KeyboardChord?
    public var onLayoutFinished: (() -> Void)?
    /// Live title menu ownership, checked at hit-test time rather than only at a display heartbeat.
    public var nativeMenuOwnsTouch: (() -> Bool)?
    public private(set) var profile: ControlProfile
    public private(set) var heldMask: UInt32 = 0
    private var state = PadSources()
    private var touchMask:UInt32 = 0
    private var controllerMask:UInt32 = 0
    private var keyboardHeld = [Int:UInt32]()
    // A captured chord must not repeat into gameplay before physical release.
    private var suppressedKeys=Set<Int>()
    private var gameplayEnabled = true
    private var titleDialogVisible = false
    public var isGameplayInputEnabled:Bool {gameplayEnabled}
    private let controllerMapper = ControllerMapper()
    private var keyboardConnected = GCKeyboard.coalesced != nil
    public private(set) var promptInput:PromptInput = .touch
    public var hardwareConnected:Bool {keyboardConnected || controllerMapper.hasController}
    private var labels = [UILabel]()
    private struct Contact { var slot:Int32; var action:PadAction; var offset:CGPoint }
    private var contacts = [ObjectIdentifier:Contact]()
    private var edit = false
    private let done = UIButton(type:.system)
    public override var canBecomeFirstResponder: Bool { true }

    public init(profile:ControlProfile = .load()) {
        self.profile = profile.validOrDefault()
        super.init(frame:.zero)
        backgroundColor = .clear; isMultipleTouchEnabled = true
        pad_sources_init(&state)
        for a in PadAction.allCases {
            let l = UILabel(); l.textAlignment = .center; l.numberOfLines = 2
            l.textColor = .white; l.font = .monospacedSystemFont(ofSize:12,weight:.semibold)
            l.layer.borderColor = UIColor.white.withAlphaComponent(0.7).cgColor
            l.layer.borderWidth = 1; l.clipsToBounds = true; l.tag = a.rawValue
            addSubview(l); labels.append(l)
        }
        done.setTitle("Done",for:.normal); done.accessibilityLabel = "Save control positions"
        done.backgroundColor = .systemBackground; done.layer.cornerRadius = 10
        done.addTarget(self,action:#selector(finishLayout),for:.touchUpInside); addSubview(done)
        let nc = NotificationCenter.default
        nc.addObserver(self,selector:#selector(lostFocus(_:)),name:UIApplication.willResignActiveNotification,object:nil)
        nc.addObserver(self,selector:#selector(keyboardLeft(_:)),name:.GCKeyboardDidDisconnect,object:nil)
        nc.addObserver(self,selector:#selector(keyboardJoined(_:)),name:.GCKeyboardDidConnect,object:nil)
        controllerMapper.onMask = { [weak self] m in self?.controllerMask=m;self?.emitCombined() }
        controllerMapper.onAxes = {[weak self] a in self?.onAxesChanged?(a)}
        controllerMapper.onDisconnect = {[weak self] in self?.cancelDepartingPointerIfReleased()}
        controllerMapper.onCaptureCancelled = {[weak self] in self?.onHardwareCaptureCancelled?()}
        controllerMapper.onDevices = { [weak self] in self?.hardwareChanged() }
        controllerMapper.onActivity = { [weak self] in
            guard let self=self else{return}
            if self.controllerMapper.hasController {self.selectPrompt(.controller)}
            else {self.selectPrompt(self.keyboardConnected ? .keyboard:.touch)}
        }
        if hardwareConnected {promptInput = keyboardConnected ? .keyboard:.controller}
        refresh()
    }
    required init?(coder:NSCoder) { fatalError("Use init(profile:)") }
    deinit { NotificationCenter.default.removeObserver(self) }

    public func replaceProfile(_ p:ControlProfile) { resetInput(); profile=p.validOrDefault();profile.save();refresh();onProfileChanged?(profile);publishPrompts() }
    /// A title settings adapter invokes this while its own menu owns navigation.
    /// UIKit ControlsEditor is only a reference/prototype, not a final external menu.
    public func setGameplayInputEnabled(_ enabled:Bool) {
        // Disable the native mapped gate before releasing Swift sources; a
        // guest poll cannot consume a queued old quick tap during remapping.
        // Resume only after sources have been reset; direct stylus never gates.
        if !enabled {
            onGameplayInputEnabled?(false)
            suppressedKeys.formUnion(keyboardHeld.keys)
        }
        gameplayEnabled=enabled;controllerMapper.setEnabled(enabled);resetInput();refresh()
        if enabled {onGameplayInputEnabled?(true)}
    }
    /// Owns only virtual touch-button visibility/hit testing while an
    /// authenticated native title Settings dialog uses the direct touch screen.
    /// Physical keyboard/controller and unclaimed stylus are not disabled.
    public func setTitleDialogVisible(_ visible:Bool) {
        guard titleDialogVisible != visible else{return}
        titleDialogVisible=visible
        if visible {clearTouchButtons();cancelDepartingPointerIfReleased()}
        refresh()
    }
    /// Nonshipping layout-test helper; final title must render its own settings page.
    public func beginLayout() { resetInput(); edit=true;refresh() }
    @objc public func finishLayout() {resetInput();edit=false;profile.save();refresh();onProfileChanged?(profile);publishPrompts();onLayoutFinished?()}
    @objc public func resetInput() {clearTouchButtons();keyboardHeld.removeAll();controllerMapper.reset();emitCombined()}
    private func clearTouchButtons() {
        contacts.removeAll();pad_sources_init(&state);touchMask=0;emitCombined()
    }
    @objc private func lostFocus(_ note:Notification) {
        cancelKeyboardCapture();cancelControllerCapture();setGameplayInputEnabled(false)
        suppressedKeys.removeAll()
    }
    @objc private func keyboardLeft(_ note:Notification) {
        let wasCapturing=keyCapture != nil
        cancelKeyboardCapture()
        keyboardConnected=false;keyboardHeld.removeAll();suppressedKeys.removeAll();emitCombined();cancelDepartingPointerIfReleased();onKeyboardConnectionChanged?(false);hardwareChanged()
        if wasCapturing {onHardwareCaptureCancelled?()}
    }
    @objc private func keyboardJoined(_ note:Notification) {
        keyboardConnected=true;onKeyboardConnectionChanged?(true);hardwareChanged()
        if promptInput == .touch {selectPrompt(.keyboard)}
    }
    private func cancelDepartingPointerIfReleased() {
        if heldMask & PadAction.cursorTap.mask == 0 {onVirtualPointerCancelled?()}
    }
    private func hardwareChanged() {
        if hardwareConnected {clearTouchButtons()}
        if !hardwareConnected {selectPrompt(.touch)}
        else if promptInput == .controller && !controllerMapper.hasController {selectPrompt(.keyboard)}
        else if promptInput == .keyboard && !keyboardConnected {selectPrompt(.controller)}
        else if promptInput == .touch {selectPrompt(keyboardConnected ? .keyboard:.controller)}
        refresh();onHardwareConnectionChanged?(hardwareConnected)
    }
    public override func didMoveToWindow() {
        super.didMoveToWindow();if window==nil {resetInput()}
    }
    public override func resignFirstResponder() -> Bool {
        let resigned=super.resignFirstResponder()
        if resigned {keyboardHeld.removeAll();emitCombined()}
        return resigned
    }
    private func emitCombined() {
        let keyboardMask=keyboardHeld.values.reduce(UInt32(0)){$0 | $1}
        let m:UInt32=gameplayEnabled ? (touchMask | controllerMask | keyboardMask):0
        guard m != heldMask else{return};heldMask=m;onMaskChanged?(m);tintButtons()
    }
    private func set(_ slot:Int32,_ m:UInt32) {touchMask=pad_sources_set(&state,slot,m);emitCombined()}
    public func selectPrompt(_ input:PromptInput) {
        promptInput=input;publishPrompts();refresh()
    }
    public func keyboardPrompts(for action:PadAction)->[InputPrompt] {
        profile.bindings[action.rawValue].chords.map{.init(text:$0.label,symbolName:"keyboard",titleMark:ControlProfile.paintKeyboardMark($0))}
    }
    public var activeHardwareController:GCController? {controllerMapper.activeController}
    public var connectedControllers:[ControllerDeviceSummary] {controllerMapper.connectedDevices}
    @discardableResult public func selectController(_ session:UUID)->Bool {
        let changed=controllerMapper.selectController(session)
        if changed {selectPrompt(.controller)}
        return changed
    }
    public func controllerPrompts(for action:PadAction,session:UUID?=nil)->[InputPrompt] {controllerMapper.prompts(for:action,session:session)}
    public func prompts(for action:PadAction)->[InputPrompt] {
        switch promptInput {
        case .touch:return [.init(text:action.title,titleMark:"")]
        case .keyboard:return keyboardPrompts(for:action)
        case .controller:return controllerPrompts(for:action)
        }
    }
    public var resolvedPrompts:[PadAction:InputPrompt] {
        // First user-added binding is the deterministic primary prompt.
        // All alternate bindings are retained and exposed by prompts(for:).
        Dictionary(uniqueKeysWithValues:PadAction.allCases.compactMap {a in prompts(for:a).first.map{(a,$0)}})
    }
    public var battleMarkNames:String {
        let order:[PadAction]=[.a,.b,.x,.y,.l,.r,.zl,.zr,.minus,.plus,.lsClick,.rsClick,.up,.down,.left,.right]
        let resolved=resolvedPrompts
        return order.map{resolved[$0]?.titleMark ?? ""}.joined(separator:",")
    }
    private func publishPrompts(){onPromptsChanged?(promptInput,resolvedPrompts)}
    public func beginKeyboardCapture(_ action:PadAction,append:Bool,authorize:@escaping()->Bool = {true},done:@escaping(InputPrompt)->Void) {
        cancelControllerCapture();keyCapture=(action,append,authorize,done);pendingModifier=nil;suppressedKeys.formUnion(keyboardHeld.keys);resetInput()
        _=becomeFirstResponder()
    }
    public func cancelKeyboardCapture(){keyCapture=nil;pendingModifier=nil}
    public func clearKeyboardBinding(_ action:PadAction) {var p=profile;p.bind(action,chord:nil);replaceProfile(p)}
    private func completeKeyCapture(_ chord:KeyboardChord) {
        guard let c=keyCapture else{return};cancelKeyboardCapture()
        guard c.authorize() else{return}
        var p=profile;p.bind(c.action,chord:chord,append:c.append);replaceProfile(p)
        selectPrompt(.keyboard);c.done(.init(text:chord.label,symbolName:"keyboard",titleMark:ControlProfile.paintKeyboardMark(chord)))
    }
    @discardableResult public func beginControllerCapture(_ action:PadAction,append:Bool,session:UUID?=nil,
        authorize:@escaping()->Bool = {true},done:@escaping(InputPrompt)->Void)->Bool {
        cancelKeyboardCapture()
        return controllerMapper.beginCapture(action,append:append,session:session,authorize:authorize){ [weak self] p in self?.selectPrompt(.controller);done(p) }
    }
    public func cancelControllerCapture(){controllerMapper.cancelCapture()}
    @discardableResult public func clearControllerBinding(_ action:PadAction,session:UUID?=nil)->Bool {
        let changed=controllerMapper.clear(action,session:session)
        if changed {publishPrompts()};return changed
    }
    public func noteDirectTouch(){
        // The GamePad stylus is a separate required gameplay channel. With
        // hardware connected, touching a battle card or other native touch
        // pane must not replace the last keyboard/controller button hints.
        // Only a real hardware input changes the active hardware profile.
        if hardwareConnected {
            if promptInput == .touch {selectPrompt(keyboardConnected ? .keyboard:.controller)}
        } else if promptInput != .touch {selectPrompt(.touch)}
    }
    public func setTouchButton(_ action:PadAction,visible:Bool,nx:Double,ny:Double,diameter:Double) {
        var p=profile;p.show(action,visible:visible);p.move(action,nx:nx,ny:ny);p.resize(action,diameter:diameter);replaceProfile(p)
    }
    private func refresh() {
        for b in profile.bindings {
            let l=labels[b.action];l.isHidden = !b.visible || (!edit && (!gameplayEnabled || hardwareConnected || titleDialogVisible))
            let a=PadAction(rawValue:b.action)!,title=a.title
            let key=keyboardPrompts(for:a).first
            l.text = key.map{title+"\n⌨ "+$0.text} ?? title
            l.accessibilityLabel=title+(key.map{", keyboard "+$0.text} ?? "")
        }
        // Do not hide the responder itself when a hardware device connects.
        done.isHidden = !edit;tintButtons();setNeedsLayout()
    }
    private func tintButtons() { for a in PadAction.allCases {
        labels[a.rawValue].backgroundColor = (heldMask & a.mask != 0 ? UIColor.systemBlue : UIColor.black).withAlphaComponent(0.56)
    }}
    private var usable: CGRect { bounds.inset(by:safeAreaInsets) }
    public override func layoutSubviews() {
        super.layoutSubviews(); let r = usable
        for b in profile.bindings {
            let d = min(CGFloat(b.diameter),max(0,min(r.width,r.height)))
            let x = r.minX + CGFloat(b.nx) * max(0,r.width-d)
            let y = r.minY + CGFloat(b.ny) * max(0,r.height-d)
            labels[b.action].frame = CGRect(x:x,y:y,width:d,height:d)
            labels[b.action].layer.cornerRadius = d/2
        }
        done.frame = CGRect(x:r.midX-37,y:r.maxY-46,width:74,height:44)
    }
    private func action(at p:CGPoint) -> PadAction? {
        for l in labels.reversed() where !l.isHidden {
            let dx = p.x-l.center.x, dy = p.y-l.center.y
            if dx*dx+dy*dy <= l.bounds.width*l.bounds.width/4 {return PadAction(rawValue:l.tag)}
        }; return nil
    }
    public override func hitTest(_ p:CGPoint,with event:UIEvent?) -> UIView? {
        guard !isHidden,alpha>0.01,isUserInteractionEnabled,point(inside:p,with:event) else {return nil}
        if edit && done.frame.contains(p) {return done}
        if !edit && (hardwareConnected || !gameplayEnabled || titleDialogVisible || nativeMenuOwnsTouch?() == true) {return nil}
        return edit || action(at:p) != nil ? self : nil
    }
    public override func touchesBegan(_ touches:Set<UITouch>,with event:UIEvent?) {
        for t in touches {
            let p=t.location(in:self)
            guard let a=action(at:p),
                  let slot=(Int32(256)...Int32(271)).first(where:{candidate in !contacts.values.contains(where:{$0.slot==candidate})}) else {continue}
            let c=labels[a.rawValue].center
            contacts[ObjectIdentifier(t)] = Contact(slot:slot,action:a,offset:CGPoint(x:p.x-c.x,y:p.y-c.y))
            if !edit && gameplayEnabled {selectPrompt(.touch);set(slot,a.mask)}
        }
    }
    public override func touchesMoved(_ touches:Set<UITouch>,with event:UIEvent?) {
        for t in touches {
            guard let c = contacts[ObjectIdentifier(t)] else {continue}; let p=t.location(in:self)
            if edit {
                let r=usable,d=labels[c.action.rawValue].bounds.width
                profile.move(c.action,nx:Double((p.x-c.offset.x-d/2-r.minX)/max(1,r.width-d)),ny:Double((p.y-c.offset.y-d/2-r.minY)/max(1,r.height-d)))
                setNeedsLayout(); layoutIfNeeded()
            } else { set(c.slot,action(at:p)?.mask ?? 0) }
        }
    }
    private func end(_ touches:Set<UITouch>) {for t in touches {if let c=contacts.removeValue(forKey:ObjectIdentifier(t)) {set(c.slot,0)}}}
    public override func touchesEnded(_ t:Set<UITouch>,with e:UIEvent?) {end(t)}
    public override func touchesCancelled(_ t:Set<UITouch>,with e:UIEvent?) {end(t)}
    private func keys(_ presses:Set<UIPress>,down:Bool) -> Set<UIPress> {
        var unhandled=Set<UIPress>()
        if keyCapture != nil {
            let candidates=presses.compactMap{$0.key}.map{KeyboardChord(key:$0)}.sorted{$0.hid<$1.hid}
            if down {
                let new=candidates.filter{!suppressedKeys.contains($0.hid)}
                suppressedKeys.formUnion(new.map{$0.hid})
                if let k=new.first(where:{!$0.isModifier}) {completeKeyCapture(k)}
                else if let modifier=new.first {pendingModifier=modifier}
            } else {
                for k in candidates {suppressedKeys.remove(k.hid)}
                if let pending=pendingModifier,candidates.contains(where:{$0.hid==pending.hid}) {completeKeyCapture(pending)}
            }
            // Capture consumes the chord; never send it to guest gameplay.
            return Set(presses.filter{$0.key==nil})
        }
        for press in presses {
            guard let key=press.key else {unhandled.insert(press);continue}
            let id=Int(key.keyCode.rawValue)
            if suppressedKeys.contains(id) {
                if !down {suppressedKeys.remove(id)}
                continue
            }
            if down && gameplayEnabled && !edit {
                if !keyboardConnected {keyboardConnected=true;hardwareChanged()}
                selectPrompt(.keyboard)
                let mask=profile.keyboardMask(key)
                if let _=keyboardHeld[id] {
                    // Repeat on a held key is not another press; retain physical ownership.
                } else if mask != 0 {
                    keyboardHeld[id]=mask;emitCombined()
                } else {unhandled.insert(press)}
            } else if let _=keyboardHeld.removeValue(forKey:id) {
                // Key release uses physical usage ID even if Shift was lifted first.
                emitCombined()
            } else {unhandled.insert(press)}
        };return unhandled
    }
    public override func pressesBegan(_ p:Set<UIPress>,with e:UIPressesEvent?) {let u=keys(p,down:true); if !u.isEmpty {super.pressesBegan(u,with:e)}}
    public override func pressesEnded(_ p:Set<UIPress>,with e:UIPressesEvent?) {let u=keys(p,down:false); if !u.isEmpty {super.pressesEnded(u,with:e)}}
    public override func pressesCancelled(_ p:Set<UIPress>,with e:UIPressesEvent?) {
        // Cancellation is not a successful modifier-only chord capture.
        let wasCapturing=keyCapture != nil
        if wasCapturing {cancelKeyboardCapture()}
        let u=keys(p,down:false)
        if wasCapturing {onHardwareCaptureCancelled?()}
        if !u.isEmpty {super.pressesCancelled(u,with:e)}
    }
}
