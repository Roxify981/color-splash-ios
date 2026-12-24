#if os(iOS) && canImport(CSIOSModCompatibilityABI)
import Foundation
import UIKit
import UniformTypeIdentifiers
import CSIOSModCompatibilityABI

private enum ModPageEvent: UInt32 {
    case selectedFiles = 1, requireConfirmation = 2, completed = 3
}
private enum ModPageCompletion: UInt32 {
    case none = 0, scanned, imported, needsConversion, cancelled, converted, applied, queuedReload, failed
}

// The one importer worker uses the same queue/store as automatic Files scans.
// No conversion implementation is guessed or registered. Only compatible raw
// data is accepted; an unrecognized format cannot become compatible by consent.
private final class CSIOSNativeModPickerWorker: @unchecked Sendable {
    static let shared = CSIOSNativeModPickerWorker()
    private let lock = NSLock()
    private var activeToken: UInt64 = 0
    private enum Mode {
        case picked, discovered(String)
    }
    private struct Pending {
        let token: UInt64
        let candidate: CSPreparedContentPack
        let mode: Mode
    }
    // Exclusively accessed on CSIOSAutomaticModScanner's serial utility queue.
    private var pending: Pending?
    private init() {}

    private func reserve(_ token: UInt64) -> Bool {
        lock.lock(); defer { lock.unlock() }
        guard token != 0, activeToken == 0 else { return false }
        activeToken = token; return true
    }
    func active(_ token: UInt64) -> Bool {
        lock.lock(); defer { lock.unlock() }
        return token != 0 && token == activeToken
    }
    private func release(_ token: UInt64) {
        lock.lock(); defer { lock.unlock() }
        if activeToken == token { activeToken = 0 }
    }
    @discardableResult private func post(_ token: UInt64, _ event: ModPageEvent, _ result: ModPageCompletion = .none) -> Bool {
        cs_ios_mod_page_post_event(token, event.rawValue, result.rawValue)
    }
    func finish(_ token: UInt64, _ result: ModPageCompletion) {
        guard active(token) else { return }
        _ = post(token, .completed, result)
        release(token)
    }
    func fail(_ token: UInt64) { finish(token, .failed) }
    func cancel(_ token: UInt64) { finish(token, .cancelled) }

    func startFiles(_ token: UInt64) -> Bool {
        guard reserve(token) else { return false }
        // Only called by the actual verified native Settings page action hook.
        // UIKit work stays on main and no guest callback waits for presentation.
        DispatchQueue.main.async { CSIOSNativeModPickerPresenter.shared.show(token) }
        return true
    }
    func selected(_ token: UInt64, source: URL) {
        guard active(token), source.isFileURL else { fail(token); return }
        guard post(token, .selectedFiles) else { release(token); return }
        CSIOSAutomaticModScanner.shared.enqueueOperation({ [self] store, checker in
            guard active(token) else { return }
            let scoped = source.startAccessingSecurityScopedResource()
            defer { if scoped { source.stopAccessingSecurityScopedResource() } }
            let home = URL(fileURLWithPath: NSHomeDirectory()).standardizedFileURL.path
            guard scoped || source.standardizedFileURL.path.hasPrefix(home + "/") else { fail(token); return }
            var error: NSError?
            var prepared: Result<CSPreparedContentPack, Error> = .failure(CSModImportError.ioFailure)
            NSFileCoordinator(filePresenter: nil).coordinate(readingItemAt: source, options: .withoutChanges, error: &error) { url in
                prepared = Result { try store.preparePickedContent(url) }
            }
            if error != nil {
                if case .success(let stage) = prepared { store.discard(stage) }
                fail(token); return
            }
            switch prepared {
            case .success(let stage): acceptPrepared(token, stage: stage, mode: .picked, store: store, checker: checker)
            case .failure: fail(token)
            }
        }, unavailable: { [self] in fail(token) })
    }
    func importDiscovered(_ token: UInt64, sourceID: String) -> Bool {
        guard sourceID.hasPrefix("source-"), sourceID.count == 55,
              sourceID.dropFirst(7).utf8.allSatisfy({ (48...57).contains($0) || (97...102).contains($0) }),
              reserve(token) else { return false }
        CSIOSAutomaticModScanner.shared.enqueueOperation({ [self] store, checker in
            guard active(token) else { return }
            do {
                let matches = try store.discoverDroppedContent().filter { $0.sourceID == sourceID }
                guard matches.count == 1, let selected = matches.first else { fail(token); return }
                let prepared = try store.prepareDroppedContent(selected)
                acceptPrepared(token, stage: prepared, mode: .discovered(sourceID), store: store, checker: checker)
            } catch { fail(token) }
        }, unavailable: { [self] in fail(token) })
        return true
    }
    private func acceptPrepared(_ token: UInt64, stage: CSPreparedContentPack, mode: Mode,
                                store: CSModPackStore, checker: CSIOSVerifiedCompatibilityChecker) {
        guard active(token), pending == nil else { store.discard(stage); fail(token); return }
        do {
            switch try store.assessPreparedContent(stage, checker: checker) {
            case .compatible:
                // User confirms the staged bare pack target inside the actual
                // title Settings page. The stage survives picker dismissal.
                pending = Pending(token: token, candidate: stage, mode: mode)
                if !post(token, .requireConfirmation) {
                    pending = nil; store.discard(stage); release(token)
                }
            case .needsConversion:
                store.discard(stage); finish(token, .needsConversion)
            case .ambiguous, .incompatible:
                store.discard(stage); fail(token)
            }
        } catch { store.discard(stage); fail(token) }
    }
    func confirm(_ token: UInt64, accept: Bool) -> Bool {
        guard active(token) else { return false }
        CSIOSAutomaticModScanner.shared.enqueueOperation({ [self] store, checker in
            guard active(token), let item = pending, item.token == token else { fail(token); return }
            pending = nil
            guard accept else { store.discard(item.candidate); cancel(token); return }
            do {
                let sourceID: String
                switch item.mode {
                case .picked:
                    sourceID = try store.adoptPreparedAsDocumentsDrop(item.candidate, confirmedTarget: true, checker: checker)
                case .discovered(let expected):
                    let pack = try store.finish(item.candidate, confirmedTarget: true, checker: checker)
                    guard pack.sourceID == expected else { fail(token); return }
                    sourceID = expected
                }
                // Final success means the real catalog confirms THIS pack is
                // validated, not merely that a multi-pack scan completed.
                CSIOSAutomaticModScanner.shared.scanForExplicitOperation { [self] complete in
                    let ready = complete && sourceID.withCString { cs_ios_mod_source_ready($0) }
                    finish(token, ready ? .imported : .failed)
                }
            } catch { store.discard(item.candidate); fail(token) }
        }, unavailable: { [self] in fail(token) })
        return true
    }
}

// Actual app's single GamePad owner supplies the presenter explicitly. No search
// through arbitrary windows or boot picker; the native guest Settings action is
// the only entry. The picker is the standard system Files UI, not a host menu.
@MainActor private final class CSIOSNativeModPickerPresenter: NSObject, UIDocumentPickerDelegate {
    static let shared = CSIOSNativeModPickerPresenter()
    private weak var presenter: UIViewController?
    private weak var activePicker: UIDocumentPickerViewController?
    private var pickerToken: UInt64 = 0
    private var bound = false
    func bind(_ owner: UIViewController) -> Bool {
        if bound { return presenter === owner }
        var hooks = CSIOSModPageBackendHooks()
        hooks.chooseFiles = { token in CSIOSNativeModPickerWorker.shared.startFiles(token) }
        hooks.importDiscovered = { token, raw in
            guard let raw = raw, let sourceID = String(validatingUTF8: raw) else { return false }
            return CSIOSNativeModPickerWorker.shared.importDiscovered(token, sourceID: sourceID)
        }
        hooks.confirmTarget = { token, accept in CSIOSNativeModPickerWorker.shared.confirm(token, accept: accept) }
        // No guessed or executable conversion. Automatic data validation/scan
        // already belongs to the production scanner.
        hooks.convertOnce = nil; hooks.scanDropped = nil
        guard cs_ios_mod_page_register_backend(&hooks) else { return false }
        presenter = owner; bound = true; return true
    }
    func show(_ token: UInt64) {
        let worker = CSIOSNativeModPickerWorker.shared
        guard bound, worker.active(token), pickerToken == 0,
              let owner = presenter, owner.viewIfLoaded?.window != nil, owner.presentedViewController == nil else {
            worker.fail(token); return
        }
        var kinds: [UTType] = [.zip, .folder, .archive]
        for ext in ["rar", "7z"] { if let kind = UTType(filenameExtension: ext) { kinds.append(kind) } }
        let picker = UIDocumentPickerViewController(forOpeningContentTypes: kinds, asCopy: false)
        picker.allowsMultipleSelection = false; picker.delegate = self
        pickerToken = token; activePicker = picker
        owner.present(picker, animated: true)
    }
    func documentPickerWasCancelled(_ controller: UIDocumentPickerViewController) {
        guard activePicker === controller, pickerToken != 0 else { return }
        let token = pickerToken; pickerToken = 0; activePicker = nil
        CSIOSNativeModPickerWorker.shared.cancel(token)
    }
    func documentPicker(_ controller: UIDocumentPickerViewController, didPickDocumentsAt urls: [URL]) {
        guard activePicker === controller, pickerToken != 0 else { return }
        let token = pickerToken; pickerToken = 0; activePicker = nil
        guard urls.count == 1, let source = urls.first, source.isFileURL else { CSIOSNativeModPickerWorker.shared.fail(token); return }
        CSIOSNativeModPickerWorker.shared.selected(token, source: source)
    }
}

@_cdecl("cs_ios_bind_native_mod_picker_presenter")
public func csIOSBindNativeModPickerPresenter(_ owner: UnsafeMutableRawPointer?) -> Bool {
    guard Thread.isMainThread, let raw = owner else { return false }
    return MainActor.assumeIsolated {
        let presenter = Unmanaged<UIViewController>.fromOpaque(raw).takeUnretainedValue()
        return CSIOSNativeModPickerPresenter.shared.bind(presenter)
    }
}
#endif
