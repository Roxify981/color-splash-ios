import Foundation

// Scope is one scan snapshot, max native catalog rows. Never publish a partial
// enumeration as complete, or silently remove a prior valid source on I/O error.
enum CSAutomaticScanPolicy {
    static let maximumCandidates = 32
    static func failureStatus(_ error: Error) -> UInt32 {
        guard let typed = error as? CSModImportError else { return 4 }
        switch typed {
        case .invalidLayout, .wrongTitle, .unsafeAsset: return 2
        case .multiplePacks, .confirmationRequired: return 3
        default: return 4
        }
    }
    static func catalogName(_ text: String) -> String {
        // The importer already bounds path components. The C title menu uses
        // fixed-size label fields; preserve safe printable ASCII, never a path.
        let bytes = text.utf8.filter { (32...126).contains($0) && $0 != 47 && $0 != 92 }.prefix(63)
        let clean = String(decoding: bytes, as: UTF8.self).trimmingCharacters(in: .whitespaces)
        return clean.isEmpty ? "Content pack" : clean
    }
    static func candidateName(relativePath: String, archive: Bool) -> String {
        let parts = relativePath.split(separator: "/")
        guard let leaf = parts.last else { return "Content pack" }
        if archive { return catalogName((String(leaf) as NSString).deletingPathExtension) }
        return catalogName(parts.count > 1 ? String(parts[parts.count - 2]) : "Content pack")
    }
}

#if os(iOS) && canImport(CSIOSModCompatibilityABI)
import CSIOSModCompatibilityABI

/// Process-lifetime production owner. C++ binds the verified immutable title
/// revision/private ContentPacks root *before* the boot call. All Files reads,
/// staging and compatibility checks are serialized on this private worker.
/// Only C++ title lifecycle code decides when the ready snapshot can be mounted.
final class CSIOSAutomaticModScanner: @unchecked Sendable {
    static let shared = CSIOSAutomaticModScanner()
    private let queue = DispatchQueue(label: "ColorSplash.files-content-import", qos: .utility)
    private let stateLock = NSLock()
    private var resumePending = false // stateLock protects only this scheduling flag
    private var store: CSModPackStore? // accessed exclusively on queue
    private let checker = CSIOSVerifiedCompatibilityChecker()
    private init() {}

    func scanAtBoot(titleID: String, version: UInt32) -> Bool {
        // The native boot worker calls before boot_runtime, never the UIKit main
        // thread. Even a failed/ambiguous mod scan does not block the base title.
        guard !Thread.isMainThread else { return false }
        return queue.sync {
            do {
                let title = try CSTitleIdentity(titleID: titleID, version: String(version))
                if let existing = store {
                    guard existing.target == title else { return false }
                } else {
                    store = try CSModPackStore(target: title)
                }
                guard let localStore = store else { return false }
                return performScan(localStore)
            } catch { return false }
        }
    }

    func scheduleScanAfterResume() {
        stateLock.lock()
        if resumePending { stateLock.unlock(); return }
        resumePending = true
        stateLock.unlock()
        queue.async { [self] in
            defer { stateLock.lock(); resumePending = false; stateLock.unlock() }
            // The first activation notification can precede verified native boot.
            // That is fine: the mandatory synchronous boot scan follows later.
            guard let localStore = store else { return }
            _ = performScan(localStore)
        }
    }

    // Explicit native menu actions share the same serial store worker. Never
    // create a second store/import queue racing an automatic lifecycle scan.
    func enqueueOperation(_ operation: @escaping (CSModPackStore, CSIOSVerifiedCompatibilityChecker) -> Void,
                          unavailable: @escaping () -> Void) {
        queue.async { [self] in
            guard let localStore = store else { unavailable(); return }
            operation(localStore, checker)
        }
    }

    func scanForExplicitOperation(_ completion: @escaping (Bool) -> Void) {
        queue.async { [self] in
            guard let localStore = store else { completion(false); return }
            completion(performScan(localStore))
        }
    }

    private func add(scan: UInt64, sourceID: String, name: String,
                     installedID: String? = nil, hash: String? = nil, status: UInt32) -> Bool {
        sourceID.withCString { source in
            CSAutomaticScanPolicy.catalogName(name).withCString { label in
                if let installedID = installedID, let hash = hash {
                    return installedID.withCString { installed in
                        hash.withCString { digest in
                            cs_ios_mod_add_scan_item(scan, source, label, installed, digest, status)
                        }
                    }
                }
                return cs_ios_mod_add_scan_item(scan, source, label, nil, nil, status)
            }
        }
    }

    private func performScan(_ localStore: CSModPackStore) -> Bool {
        let scan = cs_ios_mod_begin_scan()
        guard scan != 0 else { return false }
        let candidates: [CSModPackStore.DroppedCandidate]
        do { candidates = try localStore.discoverDroppedContent() }
        catch { _ = cs_ios_mod_finish_scan(scan, false); return false }
        guard candidates.count <= CSAutomaticScanPolicy.maximumCandidates else {
            _ = cs_ios_mod_finish_scan(scan, false); return false
        }
        for candidate in candidates {
            let fallback = CSAutomaticScanPolicy.candidateName(relativePath: candidate.relativePath, archive: candidate.isArchive)
            var accepted = false
            do {
                // Do not guess a converter for unknown formats. Compatible raw
                // replacements are validated against the immutable base tree;
                // ambiguous/conversion-needed items remain inactive.
                switch try localStore.stageAutomaticDrop(candidate, checker: checker, optedOut: { source in
                    source.withCString { cs_ios_mod_opted_out($0) }
                }) {
                case .staged(let pack, let sourceID, _, _):
                    guard sourceID == candidate.sourceID else {
                        _ = cs_ios_mod_finish_scan(scan, false); return false
                    }
                    accepted = add(scan: scan, sourceID: sourceID, name: pack.name,
                                   installedID: pack.id, hash: pack.contentSHA256, status: 0)
                case .pendingConfirmation(let pending):
                    accepted = add(scan: scan, sourceID: candidate.sourceID, name: pending.name, status: 3)
                    localStore.discard(pending)
                case .unsupported:
                    accepted = add(scan: scan, sourceID: candidate.sourceID, name: fallback, status: 2)
                }
            } catch {
                accepted = add(scan: scan, sourceID: candidate.sourceID, name: fallback,
                               status: CSAutomaticScanPolicy.failureStatus(error))
            }
            guard accepted else { _ = cs_ios_mod_finish_scan(scan, false); return false }
        }
        return cs_ios_mod_finish_scan(scan, true)
    }
}

// The reviewed C++ app boot/lifecycle must link these strong symbols. Do not
// provide a stub implementation if the real Swift module/validator is absent.
@_cdecl("cs_ios_scan_dropped_mods_at_boot")
public func csIOSScanDroppedModsAtBoot(_ titleID: UnsafePointer<CChar>?, _ version: UInt32) -> Bool {
    guard let raw = titleID, let title = String(validatingUTF8: raw) else { return false }
    return CSIOSAutomaticModScanner.shared.scanAtBoot(titleID: title, version: version)
}

@_cdecl("cs_ios_schedule_dropped_mods_scan")
public func csIOSScheduleDroppedModsScan() {
    CSIOSAutomaticModScanner.shared.scheduleScanAfterResume()
}
#endif
