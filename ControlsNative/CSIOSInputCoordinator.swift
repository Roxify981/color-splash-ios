import Foundation
import UIKit
import PadControls

/// Concrete native host input attachment. This is not a menu, renderer, game
/// launcher or extra screen. Its only visual views are the requested virtual
/// buttons, hidden automatically when any hardware input device is connected.
/// Main thread only. The C/ObjC entry points compile with CSNativeInputBridging.h.
@objc(CSIOSInputCoordinator)
public final class CSIOSInputCoordinator:NSObject {
    private let overlay:ControlOverlay
    private let settings:TitleControlsModel
    private let accessories=CSIOSAccessoryDriver()
    @objc public var onManualRequest:((String)->Void)? {didSet {accessories.manualRequest=onManualRequest}}
    private var active=false,stopped=false
    private var lastHeartbeat:CFTimeInterval?
    private var capture:(generation:UInt64,request:UInt64,action:PadAction)?
    @objc(initWithGameView:)
    public init(gameView:UIView){
        let v=ControlOverlay()
        overlay=v
        settings=TitleControlsModel(input:v)
        super.init()
        overlay.frame=gameView.bounds;overlay.autoresizingMask=[.flexibleWidth,.flexibleHeight]
        gameView.addSubview(overlay)
        overlay.onMaskChanged={cs_ps_input_mask($0)}
        overlay.onAxesChanged={a in cs_ps_input_analog(a.lx,a.ly,a.rx,a.ry)}
        overlay.onVirtualPointerCancelled={cs_ps_input_cancel_virtual()}
        overlay.onPromptsChanged={[weak self] _,_ in self?.publishPrompts()}
        overlay.onHardwareConnectionChanged={[weak self] _ in self?.publishPrompts()}
        settings.isGuestPageActive={id in cs_controls_is_active(id)}
        settings.onBindingCaptured={[weak self] g,a,p in self?.captured(g,a,p)}
        overlay.setGameplayInputEnabled(false)
        publishPrompts()
    }
    @objc(setGameInputActive:)
    public func setGameInputActive(_ on:Bool){
        guard !stopped else{return}
        if active == on{return}
        active=on;lastHeartbeat=nil;accessories.setActive(on)
        if !on {
            // Disable guest first, then clear physical sources and stale menu actions.
            cs_ps_input_enable(false);cs_controls_invalidate()
            settings.invalidatePage();capture=nil;overlay.setGameplayInputEnabled(false)
            overlay.resignFirstResponder()
        } else {
            cs_ps_input_enable(true);overlay.setGameplayInputEnabled(true)
            if overlay.window != nil {_=overlay.becomeFirstResponder()}
            publishPrompts()
        }
    }
    @objc(heartbeatAtTimestamp:)
    public func heartbeatAtTimestamp(_ timestamp:CFTimeInterval){
        guard !stopped,active else{return}
        let dt=timestamp.isFinite ? max(0,min(0.1,timestamp-(lastHeartbeat ?? timestamp))) : 0
        if timestamp.isFinite {lastHeartbeat=timestamp}
        cs_ps_input_heartbeat(dt)
        accessories.heartbeat(controller:overlay.promptInput == .controller ? overlay.activeHardwareController : nil)
        if overlay.window != nil && !overlay.isFirstResponder {_=overlay.becomeFirstResponder()}
        // Bounded work on existing UI/display heartbeat, independent of guest TPS.
        var q=CSControlsRequest()
        for _ in 0..<16 {if cs_controls_take(&q){process(q)}else{break}}
    }
    @objc public func noteDirectTouch(){if active && !stopped {overlay.noteDirectTouch()}}
    /// Call only after an explicit selection in the actual title settings.
    @objc(setTitleMicrophoneConsent:)
    public func setTitleMicrophoneConsent(_ allowed:Bool){if !stopped {accessories.setTitleMicrophoneConsent(allowed)}}
    @objc public func shutdown(){
        if stopped{return}
        setGameInputActive(false);stopped=true;overlay.removeFromSuperview()
        accessories.shutdown();cs_ps_input_clear();cs_controls_invalidate()
    }
    private func publishPrompts(){
        let source:UInt32
        switch overlay.promptInput {case .touch:source=0;case .keyboard:source=1;case .controller:source=2}
        let marks=overlay.battleMarkNames
        _=marks.withCString{cs_ps_input_publish_marks(source,$0,marks.utf8.count)}
    }
    private func payload(_ prompt:InputPrompt)->[String:Any]{
        ["text":prompt.text,"symbol":prompt.symbolName as Any? ?? NSNull(),"titleMark":prompt.titleMark]
    }
    private func snapshot(_ gen:UInt64)->[String:Any]? {
        guard let rows=settings.rows(gen),let devices=settings.controllers(gen) else{return nil}
        let data=rows.map{r in ["action":r.action.rawValue,"name":r.name,
                "touch":["x":r.touch.nx,"y":r.touch.ny,"diameter":r.touch.diameter,"visible":r.touch.visible],
                "keyboard":r.keyboard.map(payload),"controller":r.controller.map(payload),
                "activePrompt":r.activePrompt.map(payload) as Any? ?? NSNull()] as [String:Any]}
        let controllerData=devices.map{["sessionID":$0.sessionID.uuidString,"name":$0.name,"model":$0.model]}
        let mode:String
        switch overlay.promptInput {case .touch:mode="touch";case .keyboard:mode="keyboard";case .controller:mode="controller"}
        return ["rows":data,"controllers":controllerData,"activeInput":mode]
    }
    private func reply(_ g:UInt64,_ r:UInt64,_ status:UInt32,_ value:[String:Any]?=nil){
        guard cs_controls_is_active(g) else{return}
        let bytes:Data
        if let v=value,let d=try? JSONSerialization.data(withJSONObject:v) {bytes=d}
        else {bytes=Data()}
        bytes.withUnsafeBytes{raw in
            _=cs_controls_respond(g,r,status,raw.bindMemory(to:CChar.self).baseAddress,raw.count)
        }
    }
    private func cancelCapture(_ notify:Bool){
        if let c=capture {
            settings.cancelCapture(c.generation)
            if notify {reply(c.generation,c.request,UInt32(CS_CM_CANCELLED))}
        }
        capture=nil
        if active {overlay.setGameplayInputEnabled(true)}
    }
    private func captured(_ g:UInt64,_ a:PadAction,_ p:InputPrompt){
        guard let c=capture,c.generation==g,c.action==a,cs_controls_is_active(g) else{return}
        capture=nil
        overlay.setGameplayInputEnabled(true)
        reply(g,c.request,UInt32(CS_CM_CAPTURED),["action":a.rawValue,"prompt":payload(p)])
    }
    private func process(_ q:CSControlsRequest){
        let g=q.generation,r=q.request
        if q.operation==UInt32(CS_CM_CLOSE){
            cancelCapture(false);settings.closeTitlePage(g);return
        }
        guard cs_controls_is_active(g) else{return}
        func finish(_ ok:Bool){reply(g,r,UInt32(ok ? CS_CM_OK : CS_CM_INVALID))}
        if q.operation==UInt32(CS_CM_OPEN){
            cancelCapture(false);finish(settings.openVerifiedTitlePage(g));return
        }
        if q.operation==UInt32(CS_CM_SNAPSHOT){
            if let data=snapshot(g){reply(g,r,UInt32(CS_CM_OK),data)}else{finish(false)}
            return
        }
        if q.operation==UInt32(CS_CM_CANCEL_CAPTURE){cancelCapture(true);finish(true);return}
        if q.operation==UInt32(CS_CM_SELECT_CONTROLLER){
            var uuid=q.controller
            let token=withUnsafeBytes(of:&uuid){String(bytes:$0.prefix(while:{$0 != 0}),encoding:.utf8)}
            finish(token.flatMap(UUID.init(uuidString:)).map{settings.selectController(g,session:$0)} ?? false)
            return
        }
        guard let a=PadAction(rawValue:Int(q.action)) else{finish(false);return}
        switch q.operation {
        case UInt32(CS_CM_SET_TOUCH):finish(settings.touch(g,action:a,visible:q.flags & 1 != 0,x:q.x,y:q.y,diameter:q.diameter))
        case UInt32(CS_CM_CLEAR_KEY):finish(settings.clearKeyboard(g,action:a))
        case UInt32(CS_CM_CLEAR_CONTROLLER):finish(settings.clearController(g,action:a))
        case UInt32(CS_CM_CAPTURE_KEY),UInt32(CS_CM_CAPTURE_CONTROLLER):
            cancelCapture(true)
            // Suspend ordinary mapped controls, NOT the game's own scheduler,
            // draw loop or actual direct touchscreen while the title captures.
            overlay.setGameplayInputEnabled(false)
            capture=(g,r,a)
            let ok=q.operation==UInt32(CS_CM_CAPTURE_KEY)
                ? settings.captureKeyboard(g,action:a,append:q.flags & 1 != 0)
                : settings.captureController(g,action:a,append:q.flags & 1 != 0)
            if ok {reply(g,r,UInt32(CS_CM_PENDING))}
            else {cancelCapture(false);finish(false)}
        default:finish(false)
        }
    }
}
