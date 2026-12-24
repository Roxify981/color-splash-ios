import Foundation

/// Data-only bridge for the title's own settings UI. No view or external menu.
/// Caller must be the real game menu adapter. UIKit/guest-thread routing and
/// version-specific title menu row drawing are not implemented by this class.
/// Use on the same main thread as ControlOverlay.
public struct TitleControlRow {
    public let action:PadAction
    public let name:String
    public let touch:ControlBinding
    public let keyboard:[InputPrompt]
    public let controller:[InputPrompt]
    public let activePrompt:InputPrompt?
}
@MainActor public final class TitleControlsModel {
    private let input:ControlOverlay
    private var active:UInt64=0,previous:UInt64=0
    private var selectedControllerSession:UUID?
    /// Additional live title-thread authorization (mailbox generation). Invoked
    /// again immediately before applying captured keyboard/controller bindings.
    public var isGuestPageActive:((UInt64)->Bool)?
    private func valid(_ id:UInt64)->Bool {id != 0 && id==active && (isGuestPageActive?(id) ?? true)}
    public var onBindingCaptured:((UInt64,PadAction,InputPrompt)->Void)?
    public init(input:ControlOverlay){self.input=input}
    /// Call only after version-verified guest page entry, not on an ordinary
    /// fullscreen overlay or generic paused state.
    @discardableResult public func openVerifiedTitlePage(_ id:UInt64)->Bool {
        guard id>previous,id != 0,isGuestPageActive?(id) ?? true else{return false}
        invalidatePage();active=id;previous=id;return true
    }
    public func rows(_ id:UInt64)->[TitleControlRow]? {
        guard valid(id) else{return nil}
        return PadAction.allCases.map {a in
            TitleControlRow(action:a,name:a.title,touch:input.profile.bindings[a.rawValue],
                keyboard:input.keyboardPrompts(for:a),controller:input.controllerPrompts(for:a,session:selectedControllerSession),
                activePrompt:input.prompts(for:a).first)
        }
    }
    public func controllers(_ id:UInt64)->[ControllerDeviceSummary]? {
        guard valid(id) else{return nil}
        return input.connectedControllers
    }
    @discardableResult public func selectController(_ id:UInt64,session:UUID)->Bool {
        guard valid(id),input.selectController(session) else{return false}
        selectedControllerSession=session;return true
    }
    @discardableResult public func touch(_ id:UInt64,action:PadAction,visible:Bool,x:Double,y:Double,diameter:Double)->Bool {
        guard valid(id),x.isFinite,y.isFinite,diameter.isFinite else{return false}
        input.setTouchButton(action,visible:visible,nx:x,ny:y,diameter:diameter);return true
    }
    @discardableResult public func captureKeyboard(_ id:UInt64,action:PadAction,append:Bool)->Bool {
        guard valid(id) else{return false}
        input.beginKeyboardCapture(action,append:append,authorize:{[weak self] in self?.valid(id)==true}){[weak self] p in
            guard let self=self,self.valid(id) else{return};self.onBindingCaptured?(id,action,p)
        };return true
    }
    @discardableResult public func captureController(_ id:UInt64,action:PadAction,append:Bool)->Bool {
        guard valid(id),let session=selectedControllerSession else{return false}
        return input.beginControllerCapture(action,append:append,session:session,
            authorize:{[weak self] in self?.valid(id)==true}){[weak self] p in
            guard let self=self,self.valid(id) else{return};self.onBindingCaptured?(id,action,p)
        }
    }
    @discardableResult public func clearKeyboard(_ id:UInt64,action:PadAction)->Bool {
        guard valid(id) else{return false};input.clearKeyboardBinding(action);return true
    }
    @discardableResult public func clearController(_ id:UInt64,action:PadAction)->Bool {
        guard valid(id),let session=selectedControllerSession else{return false}
        return input.clearControllerBinding(action,session:session)
    }
    public func cancelCapture(_ id:UInt64){
        guard id != 0,id==active else{return}
        input.cancelKeyboardCapture();input.cancelControllerCapture()
    }
    public func closeTitlePage(_ id:UInt64){if id != 0 && id==active {invalidatePage()}}
    public func invalidatePage(){
        active=0;selectedControllerSession=nil;input.cancelKeyboardCapture();input.cancelControllerCapture()
    }
}
