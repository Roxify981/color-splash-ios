import Foundation
import UIKit
import GameController
import CoreHaptics
@preconcurrency import AVFoundation

/// Main-thread native callback consumer. No screens, network, audio recording
/// file, generated sound or external manual browser. Microphone level is opt-in;
/// the existing upstream Held-A accessibility path always remains available.
@MainActor final class CSIOSAccessoryDriver {
    private var active=false,consent=false,requestInFlight=false
    private var micEngine:AVAudioEngine?
    private var hapticEngine:CHHapticEngine?
    private var hapticController:ObjectIdentifier?
    private var player:(any CHHapticPatternPlayer)?
    var manualRequest:((String)->Void)?
    func setActive(_ a:Bool) {
        active=a;cs_ios_accessories_set_active(a)
        if !a {stopHaptics();stopMic()}
    }
    func setTitleMicrophoneConsent(_ allowed:Bool){
        consent=allowed
        if !allowed {cs_ios_mic_consent(false);stopMic()}
        else {refreshMic()}
    }
    func shutdown(){
        setActive(false);consent=false;cs_ios_accessories_reset()
    }
    func heartbeat(controller:GCController?){
        guard active else{return}
        var r=CSIOSRumble()
        if cs_ios_take_rumble(&r){play(r,on:controller)}
        if let cb=manualRequest {
            let n=cs_ios_take_manual(nil,0)
            if n>0 && n<=4097 {
                var out=[CChar](repeating:0,count:n)
                let got=out.withUnsafeMutableBufferPointer{cs_ios_take_manual($0.baseAddress,$0.count)}
                if got>0 && got<=n,let path=out.withUnsafeBufferPointer({$0.baseAddress.flatMap {String(validatingUTF8:$0)}}){cb(path)}
            }
        }
        refreshMic()
    }
    private func stopHaptics(){
        try? player?.stop(atTime:CHHapticTimeImmediate)
        player=nil
        hapticEngine?.stop(completionHandler:nil);hapticEngine=nil;hapticController=nil
    }
    private func play(_ packet:CSIOSRumble,on controller:GCController?){
        try? player?.stop(atTime:CHHapticTimeImmediate);player=nil
        let n=Int(packet.bits);guard n>0,n<=120 else{return}
        let id=controller.map(ObjectIdentifier.init)
        do {
            if hapticEngine==nil || hapticController != id {
                stopHaptics()
                if let pad=controller?.haptics,pad.supportedLocalities.contains(.default) {
                    hapticEngine=pad.createEngine(withLocality:.default)
                } else if CHHapticEngine.capabilitiesForHardware().supportsHaptics {
                    hapticEngine=try CHHapticEngine()
                }
                hapticController=id
            }
            guard let engine=hapticEngine else{return}
            engine.playsHapticsOnly=true
            try engine.start()
            let bytes=withUnsafeBytes(of:packet.data){Array($0)}
            func bit(_ i:Int)->Bool {bytes[i/8] & (1 << UInt8(i%8)) != 0}
            let params=[CHHapticEventParameter(parameterID:.hapticIntensity,value:0.75),
                        CHHapticEventParameter(parameterID:.hapticSharpness,value:0.25)]
            var events=[CHHapticEvent](),i=0
            while i<n {
                if !bit(i){i+=1;continue}
                let start=i
                while i<n && bit(i){i+=1}
                events.append(CHHapticEvent(eventType:.hapticContinuous,parameters:params,
                    relativeTime:Double(start)/120,duration:Double(i-start)/120))
            }
            if events.isEmpty{return}
            let pattern=try CHHapticPattern(events:events,parameters:[])
            let p=try engine.makePlayer(with:pattern);player=p;try p.start(atTime:CHHapticTimeImmediate)
        } catch {stopHaptics()}
    }
    private func stopMic(){
        if let e=micEngine {e.inputNode.removeTap(onBus:0);e.stop();micEngine=nil}
        cs_ios_set_mic_level(0)
    }
    nonisolated private static func consumeMicLevel(_ buffer:AVAudioPCMBuffer,_ time:AVAudioTime){
        let n=Int(buffer.frameLength)
        guard n>0,let channel=buffer.floatChannelData?[0] else{cs_ios_set_mic_level(0);return}
        var sum:Float=0
        for i in 0..<n {let v=channel[i];sum += v*v}
        cs_ios_set_mic_level((sum / Float(n)).squareRoot())
    }
    private func refreshMic(){
        // Neither the guest's MICOpen nor merely launching the app grants access.
        guard active,consent,cs_ios_mic_requested(),
              (Bundle.main.object(forInfoDictionaryKey:"NSMicrophoneUsageDescription") as? String)?.isEmpty==false else {
            cs_ios_mic_consent(false);stopMic();return
        }
        let session=AVAudioSession.sharedInstance()
        // Audio backend owns its category/activation. Never disrupt original
        // game output or turn on a recording session from this callback.
        guard session.category == .playAndRecord || session.category == .record else {
            cs_ios_mic_consent(false);stopMic();return
        }
        let undetermined:Bool,granted:Bool
        if #available(iOS 17.0,*) {
            let permission=AVAudioApplication.shared.recordPermission
            undetermined=permission == .undetermined;granted=permission == .granted
        } else {
            let permission=session.recordPermission
            undetermined=permission == .undetermined;granted=permission == .granted
        }
        if undetermined {
            if !requestInFlight {
                requestInFlight=true
                let completion: @Sendable (Bool) -> Void = {[weak self] allowed in
                    DispatchQueue.main.async{[weak self] in
                        guard let self=self else{return};self.requestInFlight=false
                        if allowed && self.active && self.consent{self.refreshMic()}
                    }
                }
                if #available(iOS 17.0,*) {AVAudioApplication.requestRecordPermission(completionHandler:completion)}
                else {session.requestRecordPermission(completion)}
            };return
        }
        guard granted else{cs_ios_mic_consent(false);stopMic();return}
        cs_ios_mic_consent(true)
        guard micEngine==nil else{return}
        let e=AVAudioEngine(),node=e.inputNode,format=node.inputFormat(forBus:0)
        guard format.sampleRate>0,format.channelCount>0 else{cs_ios_mic_consent(false);return}
        // Process transient amplitude only. No storage, speech recognition,
        // transmission, format export or playback of microphone data.
        node.installTap(onBus:0,bufferSize:512,format:format,block:Self.consumeMicLevel)
        do {try e.start();micEngine=e}
        catch {node.removeTap(onBus:0);e.stop();cs_ios_mic_consent(false)}
    }
}
