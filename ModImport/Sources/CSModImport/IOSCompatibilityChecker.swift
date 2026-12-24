import Foundation

// Pure argument/result policy, shared by the actual iOS wrapper and portable
// tests. Unknown native status is fail-closed, never automatic activation.
enum CSNativeCompatibilityBridgePolicy {
    static func version(_ target: CSTitleIdentity) throws -> UInt32 {
        guard let text = target.version, let value = UInt32(text), String(value) == text else {
            throw CSModImportError.wrongTitle
        }
        return value
    }
    static func decision(_ status: UInt32) throws -> CSCompatibilityDecision {
        switch status {
        case 0: return .compatible
        case 1: return .needsConversion
        case 2: return .ambiguous
        case 3: return .incompatible
        default: throw CSModImportError.ioFailure
        }
    }
}

#if os(iOS) && canImport(CSIOSModCompatibilityABI)
import CSIOSModCompatibilityABI

/// Uses the title's actual immutable base content/revision binding. Only the
/// app's private staged/installed pack tree is supplied; the native validator
/// owns full path containment, format, and bounded baseline compatibility checks.
/// Never infer compatibility merely from path extension or from import success.
public struct CSIOSVerifiedCompatibilityChecker: CSModCompatibilityChecker {
    public init() {}
    public func assess(content: URL, for target: CSTitleIdentity) throws -> CSCompatibilityDecision {
        let version = try CSNativeCompatibilityBridgePolicy.version(target)
        guard content.isFileURL, content.lastPathComponent == "content" else {
            throw CSModImportError.unsafeAsset
        }
        let directory = content.standardizedFileURL
        let attributes = try directory.resourceValues(forKeys: [.isDirectoryKey, .isSymbolicLinkKey])
        guard attributes.isDirectory == true, attributes.isSymbolicLink != true else {
            throw CSModImportError.unsafeAsset
        }
        // Bounded diagnostic storage; only the typed result is returned to the
        // title-owned menu. Never print native diagnostics or private paths.
        var reason = [CChar](repeating: 0, count: 256)
        let status: UInt32 = directory.withUnsafeFileSystemRepresentation { nativePath in
            guard let nativePath = nativePath else { return UInt32(3) }
            return target.titleID.withCString { titleID in
                reason.withUnsafeMutableBufferPointer { chars in
                    cs_ios_assess_content_pack(nativePath, titleID, version, chars.baseAddress, chars.count)
                }
            }
        }
        return try CSNativeCompatibilityBridgePolicy.decision(status)
    }
}
#endif
