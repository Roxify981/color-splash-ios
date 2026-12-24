import Foundation

public enum CSModImportError: LocalizedError {
    case cancelled, accessDenied, invalidLayout, wrongTitle, multiplePacks, unsafeAsset, tooLarge, changedDuringRead, confirmationRequired, ioFailure, converterInvalid
    public var errorDescription: String? {
        switch self {
        case .cancelled: return "Import cancelled."
        case .accessDenied: return "The chosen folder or ZIP could not be read."
        case .invalidLayout: return "Choose a pack containing a content folder."
        case .wrongTitle: return "This pack is marked for another game or region."
        case .multiplePacks: return "Select one mod pack folder or ZIP at a time."
        case .unsafeAsset: return "Only supported data replacement files are accepted; code, deletion markers and links are not supported."
        case .tooLarge: return "This pack exceeds the supported storage or file limits."
        case .changedDuringRead: return "The selected files changed or the archive failed verification."
        case .confirmationRequired: return "Confirm the game and revision before installing this unlabelled pack."
        case .ioFailure: return "The pack could not be saved."
        case .converterInvalid: return "The selected data converter is unavailable or did not produce valid assets."
        }
    }
}

public struct CSTitleIdentity: Equatable {
    public let titleID: String
    public let version: String?
    public init(titleID: String, version: String? = nil) throws {
        let normalized = titleID.lowercased()
        guard Self.isTitleID(normalized), normalized.hasPrefix("00050000") else { throw CSModImportError.wrongTitle }
        self.titleID = normalized
        self.version = version
    }
    static func isTitleID(_ text: String) -> Bool {
        text.utf8.count == 16 && text.lowercased().utf8.allSatisfy {
            (48...57).contains($0) || (97...102).contains($0)
        }
    }
}

public struct CSImportLimits {
    let entries: Int
    let fileBytes: UInt64
    let totalBytes: UInt64
    public init(entries: Int = 40_000, fileBytes: UInt64 = 512 << 20, totalBytes: UInt64 = 4 << 30) {
        self.entries = max(1, entries)
        self.fileBytes = max(1, fileBytes)
        self.totalBytes = max(1, totalBytes)
    }
}

struct CSInputRecord {
    let path: [String]
    let size: UInt64
}
struct CSPlanFile {
    let input: Int
    let relative: [String]
    let size: UInt64
}
struct CSImportPlan {
    let files: [CSPlanFile]
    let name: String
    let labelledTitle: Bool
}

enum CSLayout {
    static let deniedExtensions: Set<String> = [
        "rpx", "rpl", "elf", "dol", "wps", "wuhb", "so", "dylib", "dll", "exe",
        "com", "bat", "cmd", "sh", "zsh", "bash", "ps1", "py", "lua", "js", "mjs",
        "wasm", "jar", "class", "ipa", "app", "framework", "o", "a", "bc", "metallib",
        "spv", "glsl", "hlsl", "metal", "shader", "patch", "ips", "bps", "asm", "cheat",
        "zip", "7z", "rar", "wua", "wux", "wud"
    ]
    // The resolver uses ASCII case fold; accepting broader names would differ by filesystem.
    static func parse(_ raw: String, directory: Bool = false) throws -> [String] {
        var text = raw
        if directory && text.hasSuffix("/") { text.removeLast() }
        guard !text.isEmpty, text.utf8.count <= 1024, !text.hasPrefix("/"),
              !text.contains("\\"), !text.contains(":") else { throw CSModImportError.unsafeAsset }
        let parts = text.split(separator: "/", omittingEmptySubsequences: false).map(String.init)
        guard parts.count <= 64, parts.allSatisfy({
            !$0.isEmpty && $0 != "." && $0 != ".." && $0.utf8.count <= 255 &&
            $0.utf8.allSatisfy { (32...126).contains($0) } && !$0.hasSuffix(".") &&
            $0 == $0.trimmingCharacters(in: .whitespaces)
        }) else { throw CSModImportError.unsafeAsset }
        return parts
    }
    static func benignMetadata(_ path: [String]) -> Bool {
        path.contains("__MACOSX") || path.last == ".DS_Store"
    }
    static func validateAssetPath(_ path: [String]) throws {
        guard !path.isEmpty, !path.contains(where: { $0.hasPrefix(".") }) else { throw CSModImportError.unsafeAsset }
        for part in path {
            if let ext = part.split(separator: ".").last?.lowercased(),
               part.contains("."), deniedExtensions.contains(ext) { throw CSModImportError.unsafeAsset }
        }
    }
    static func checkMagic(_ data: Data) throws {
        let prefixes: [[UInt8]] = [
            [0x7f, 0x45, 0x4c, 0x46], [0x4d, 0x5a], [0x00, 0x61, 0x73, 0x6d],
            [0xfe, 0xed, 0xfa, 0xce], [0xfe, 0xed, 0xfa, 0xcf], [0xce, 0xfa, 0xed, 0xfe],
            [0xcf, 0xfa, 0xed, 0xfe], [0xca, 0xfe, 0xba, 0xbe], [0xbe, 0xba, 0xfe, 0xca],
            [0x23, 0x21], [0x1b, 0x4c, 0x75, 0x61],
            [0x50, 0x4b, 0x03, 0x04], [0x50, 0x41, 0x54, 0x43, 0x48]
        ]
        guard !prefixes.contains(where: { data.starts(with: $0) }) else { throw CSModImportError.unsafeAsset }
    }
    static func plan(_ records: [CSInputRecord], title: CSTitleIdentity, fallbackName: String,
                     limits: CSImportLimits) throws -> CSImportPlan {
        guard records.count <= limits.entries else { throw CSModImportError.tooLarge }
        var seenRoot: [String]? = nil
        var files: [CSPlanFile] = []
        var labelled = false
        var total: UInt64 = 0
        for (i, input) in records.enumerated() {
            let parts = input.path
            if benignMetadata(parts) { continue }
            try validateAssetPath(parts)
            let folded = parts.map { $0.lowercased() }
            guard let contentIndex = folded.firstIndex(of: "content"),
                  contentIndex + 1 < parts.count else { continue }
            let root = Array(parts.prefix(contentIndex))
            if let previous = seenRoot, previous != root { throw CSModImportError.multiplePacks }
            seenRoot = root
            let titleParts = root.filter(CSTitleIdentity.isTitleID)
            if !titleParts.isEmpty {
                guard titleParts.allSatisfy({ $0.lowercased() == title.titleID }) else { throw CSModImportError.wrongTitle }
                labelled = true
            }
    
            let relative = Array(parts[(contentIndex + 1)...])
            guard input.size <= limits.fileBytes, input.size <= limits.totalBytes - total else {
                throw CSModImportError.tooLarge
            }
            total += input.size
            files.append(CSPlanFile(input: i, relative: relative, size: input.size))
        }
        guard let root = seenRoot, !files.isEmpty else { throw CSModImportError.invalidLayout }
        // A pack that attempts a code, metadata or DLC mount is not silently imported.
        for record in records where record.path.starts(with: root) {
            let remaining = record.path.dropFirst(root.count)
            if let first = remaining.first, ["code", "meta", "aoc"].contains(first.lowercased()) {
                throw CSModImportError.unsafeAsset
            }
        }
        try collisionCheck(files.map(\.relative))
        let rawName = root.last ?? fallbackName
        let name = String(rawName.trimmingCharacters(in: .whitespacesAndNewlines).prefix(120))
        return CSImportPlan(files: files, name: name.isEmpty ? "Imported pack" : name, labelledTitle: labelled)
    }
    // Prevent exact duplicates, case-fold duplicates, and file/directory collisions.
    static func collisionCheck(_ paths: [[String]]) throws {
        var prefixes: [String: String] = [:]
        var leaves = Set<String>()
        for path in paths {
            for count in 1...path.count {
                let spelling = path.prefix(count).joined(separator: "/")
                let key = spelling.lowercased()
                if let previous = prefixes[key], previous != spelling { throw CSModImportError.unsafeAsset }
                if leaves.contains(key) { throw CSModImportError.unsafeAsset }
                if count == path.count {
                    if prefixes[key] != nil { throw CSModImportError.unsafeAsset }
                    leaves.insert(key)
                }
                prefixes[key] = spelling
            }
        }
    }
}
