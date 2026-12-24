import Foundation
import CryptoKit


public struct CSImportedContentPack: Codable {
    public let schema: Int
    public let id: String
    public let name: String
    public let targetTitleID: String
    public let targetVersion: String?
    public let contentSHA256: String
    public let sourceSHA256: String
    public let converterID: String?
    public let converterVersion: String?
    public let revisionUnverifiedApproved: Bool
    public let sourceRelativePath: String?
    public let sourceLocator: String?
    public let sourceID: String?
}

// A trusted native, statically linked data converter only. No module or
// executable is ever supplied by a pack. Implementations must respect limits
// while writing and may modify only this isolated staging directory.
public protocol CSContentDataConverter {
    var identifier: String { get }
    var version: String { get }
    func convertContent(at stagedContent: URL, for target: CSTitleIdentity, limits: CSImportLimits) throws
}
public final class CSPreparedContentPack {
    public let name: String
    public let requiresTargetConfirmation: Bool
    public let target: CSTitleIdentity
    fileprivate let id: String
    fileprivate let directory: URL
    fileprivate let sourceRelativePath: String?
    fileprivate init(name: String, id: String, target: CSTitleIdentity, directory: URL, requiresConfirmation: Bool, sourceRelativePath: String?) {
        self.name = name; self.id = id; self.target = target; self.directory = directory
        self.requiresTargetConfirmation = requiresConfirmation; self.sourceRelativePath = sourceRelativePath
    }
}
public enum CSImportStage: String { case reading, copying, validating, converting, installing }
public enum CSCompatibilityDecision { case compatible, needsConversion, ambiguous, incompatible }
// Concrete runtime supplies evidence that replacement paths and data formats
// are understood by this title/revision, not merely an extension allowlist.
public protocol CSModCompatibilityChecker {
    func assess(content: URL, for target: CSTitleIdentity) throws -> CSCompatibilityDecision
}
public enum CSAutoDropResult {
    case staged(pack: CSImportedContentPack, sourceID: String, sourceLocator: String, defaultEnable: Bool)
    case pendingConfirmation(CSPreparedContentPack)
    case unsupported
}

public final class CSModPackStore {
    private let fm = FileManager.default
    public let target: CSTitleIdentity
    public let limits: CSImportLimits
    public let installedRoot: URL
    private let documentsRootOverride: URL? // isolated test fixture only
    private struct Input {
        let record: CSInputRecord
        let read: ((Data) throws -> Void) throws -> Void
    }
    public convenience init(target: CSTitleIdentity, limits: CSImportLimits = .init()) throws {
        let appSupport = try FileManager.default.url(for: .applicationSupportDirectory, in: .userDomainMask,
                                                    appropriateFor: nil, create: true)
        try self.init(target: target, limits: limits,
                      installedRoot: appSupport.appendingPathComponent("ColorSplash/ContentPacks", isDirectory: true))
    }
    // Internal for isolated synthetic tests; normal host API uses its app container.
    init(target: CSTitleIdentity, limits: CSImportLimits, installedRoot: URL, documentsRootOverride: URL? = nil) throws {
        self.target = target; self.limits = limits; self.installedRoot = installedRoot; self.documentsRootOverride = documentsRootOverride
        try fm.createDirectory(at: installedRoot, withIntermediateDirectories: true,
                               attributes: [.posixPermissions: 0o700])
    }
    private func makePrivateDirectory(_ url: URL) throws {
        try fm.createDirectory(at: url, withIntermediateDirectories: false, attributes: [.posixPermissions: 0o700])
    }
    private func localRead(_ url: URL, consumer: (Data) throws -> Void) throws {
        let values = try url.resourceValues(forKeys: [.isRegularFileKey, .isSymbolicLinkKey])
        guard values.isRegularFile == true, values.isSymbolicLink != true else { throw CSModImportError.unsafeAsset }
        let attrs = try fm.attributesOfItem(atPath: url.path)
        if let links = attrs[.referenceCount] as? NSNumber, links.intValue != 1 { throw CSModImportError.unsafeAsset }
        let handle = try FileHandle(forReadingFrom: url)
        defer { try? handle.close() }
        while let bytes = try handle.read(upToCount: 128 * 1024), !bytes.isEmpty { try consumer(bytes) }
    }
    private func folderInputs(_ selected: URL, contentOnly: Bool = false, ancestry: [String] = []) throws -> [Input] {
        var results: [Input] = []; var entries = 0
        func walk(_ folder: URL, _ prefix: [String]) throws {
            let keys: Set<URLResourceKey> = [.isDirectoryKey, .isRegularFileKey, .isSymbolicLinkKey, .fileSizeKey]
            for child in try fm.contentsOfDirectory(at: folder, includingPropertiesForKeys: Array(keys)) {
                entries += 1
                guard entries <= limits.entries else { throw CSModImportError.tooLarge }
                let component = try CSLayout.parse(child.lastPathComponent)
                guard component.count == 1 else { throw CSModImportError.unsafeAsset }
                let path = prefix + component
                _ = try CSLayout.parse(path.joined(separator: "/"))
                let values = try child.resourceValues(forKeys: keys)
                guard values.isSymbolicLink != true else { throw CSModImportError.unsafeAsset }
                if CSLayout.benignMetadata(path) && !contentOnly { continue }
                if values.isDirectory == true { try walk(child, path); continue }
                guard values.isRegularFile == true, let size = values.fileSize, size >= 0 else {
                    throw CSModImportError.unsafeAsset
                }
                let record = CSInputRecord(path: path, size: UInt64(size))
                results.append(Input(record: record, read: { consume in
                    try self.localRead(child, consumer: consume)
                }))
            }
        }
        let info = try selected.resourceValues(forKeys: [.isDirectoryKey, .isSymbolicLinkKey])
        guard info.isDirectory == true, info.isSymbolicLink != true else { throw CSModImportError.unsafeAsset }
        let prefix = contentOnly || selected.lastPathComponent.lowercased() == "content" ? ["content"] : []
        try walk(selected, ancestry + prefix)
        return results
    }
    private func archiveCatalog(_ selected: URL, ancestry: [String]) throws -> [CSArchiveItem] {
        let cursor = try CSArchiveCursor(selected)
        var records: [CSArchiveItem] = []; var total: UInt64 = 0
        while let entry = try cursor.next() {
            guard records.count < limits.entries, entry.size <= limits.fileBytes,
                  entry.size <= limits.totalBytes - total else { throw CSModImportError.tooLarge }
            total += entry.size
            let path = ancestry + entry.path
            _ = try CSLayout.parse(path.joined(separator: "/"))
            if !CSLayout.benignMetadata(path) { try CSLayout.validateAssetPath(path) }
            records.append(CSArchiveItem(path: path, size: entry.size, directory: entry.directory))
            try cursor.skip()
        }
        return records
    }
    private func write(_ input: Input, to destination: URL) throws {
        try fm.createDirectory(at: destination.deletingLastPathComponent(), withIntermediateDirectories: true,
                               attributes: [.posixPermissions: 0o700])
        guard !fm.fileExists(atPath: destination.path),
              fm.createFile(atPath: destination.path, contents: nil, attributes: [.posixPermissions: 0o600]) else {
            throw CSModImportError.ioFailure
        }
        let handle = try FileHandle(forWritingTo: destination)
        defer { try? handle.close() }
        var bytes: UInt64 = 0
        var head = Data()
        try input.read { chunk in
            guard UInt64(chunk.count) <= input.record.size - bytes else { throw CSModImportError.changedDuringRead }
            if head.count < 16 { head.append(chunk.prefix(16 - head.count)); try CSLayout.checkMagic(head) }
            try handle.write(contentsOf: chunk)
            bytes += UInt64(chunk.count)
        }
        guard bytes == input.record.size else { throw CSModImportError.changedDuringRead }
        try handle.synchronize()
    }
    // Called under a transient coordinated read, only for selected file URLs.
    public func preparePickedContent(_ source: URL, progress: ((CSImportStage) -> Void)? = nil) throws -> CSPreparedContentPack {
        try prepare(source, ancestry: [], sourceRelativePath: nil, progress: progress)
    }
    private func prepare(_ source: URL, ancestry: [String], sourceRelativePath: String?,
                         progress: ((CSImportStage) -> Void)?) throws -> CSPreparedContentPack {
        progress?(.reading)
        let sourceInfo = try source.resourceValues(forKeys: [.isDirectoryKey, .isSymbolicLinkKey, .isRegularFileKey])
        guard sourceInfo.isSymbolicLink != true else { throw CSModImportError.unsafeAsset }
        var input: [Input] = []
        var catalog: [CSArchiveItem] = []
        var archive = false
        if sourceInfo.isDirectory == true {
            input = try folderInputs(source, ancestry: ancestry)
        } else if sourceInfo.isRegularFile == true && CSArchiveCursor.supported.contains(source.pathExtension.lowercased()) {
            catalog = try archiveCatalog(source, ancestry: ancestry)
            archive = true
        } else { throw CSModImportError.invalidLayout }
        let fallback = source.lastPathComponent.lowercased() == "content" ? "Content pack"
            : source.deletingPathExtension().lastPathComponent
        let fileCatalog = catalog.enumerated().filter { !$0.element.directory }
        let records = archive ? fileCatalog.map { CSInputRecord(path: $0.element.path, size: $0.element.size) } : input.map(\.record)
        let plan = try CSLayout.plan(records, title: target, fallbackName: fallback, limits: limits)
        let id = UUID().uuidString.lowercased()
        let stage = installedRoot.appendingPathComponent(".stage-" + id, isDirectory: true)
        try makePrivateDirectory(stage)
        var committed = false
        defer { if !committed { try? fm.removeItem(at: stage) } }
        let content = stage.appendingPathComponent("content", isDirectory: true)
        try makePrivateDirectory(content)
        let required = plan.files.reduce(UInt64(0)) { $0 + $1.size }
        if let free = try? stage.resourceValues(forKeys: [.volumeAvailableCapacityKey]).volumeAvailableCapacity,
           free >= 0, UInt64(free) < required { throw CSModImportError.tooLarge }
        progress?(.copying)
        if archive {
            let targets = Dictionary(uniqueKeysWithValues: plan.files.map { (fileCatalog[$0.input].offset, $0) })
            let cursor = try CSArchiveCursor(source)
            for (index, expected) in catalog.enumerated() {
                guard let entry = try cursor.next(), CSArchiveItem(path: ancestry + entry.path, size: entry.size, directory: entry.directory) == expected else {
                    throw CSModImportError.changedDuringRead
                }
                if let file = targets[index] {
                    let destination = file.relative.reduce(content) { $0.appendingPathComponent($1) }
                    try write(Input(record: records[file.input], read: { try cursor.consume($0) }), to: destination)
                } else { try cursor.skip() }
            }
            guard try cursor.next() == nil else { throw CSModImportError.changedDuringRead }
        } else {
            for file in plan.files {
                try write(input[file.input], to: file.relative.reduce(content) { $0.appendingPathComponent($1) })
            }
        }
        committed = true
        // The directory label establishes the title at most, never compatibility/revision.
        return CSPreparedContentPack(name: plan.name, id: id, target: target, directory: stage,
                                     requiresConfirmation: true, sourceRelativePath: sourceRelativePath)
    }

    public static func stableSourceID(_ normalizedLocator: String) -> String {
        "source-" + SHA256.hash(data: Data(normalizedLocator.lowercased().utf8)).prefix(24).map { String(format: "%02x", $0) }.joined()
    }
    public struct DroppedCandidate: Equatable {
        public let relativePath: String
        public let isArchive: Bool
        public var sourceID: String { CSModPackStore.stableSourceID(relativePath) }
        fileprivate let components: [String]
    }
    private func documentsRoot() throws -> URL {
        if let fixture = documentsRootOverride { return fixture }
        return try fm.url(for: .documentDirectory, in: .userDomainMask, appropriateFor: nil, create: true)
    }
    // Discovery is metadata-only and bounded. It does not import, process,
    // delete, enable, or open other apps' documents. Call on the import worker.
    public func discoverDroppedContent() throws -> [DroppedCandidate] {
        let root = try documentsRoot()
        var result: [DroppedCandidate] = []; var scanned=0
        func walk(_ folder: URL, _ prefix: [String]) throws {
            let keys: [URLResourceKey] = [.isDirectoryKey,.isRegularFileKey,.isSymbolicLinkKey]
            for child in try fm.contentsOfDirectory(at: folder, includingPropertiesForKeys: keys) {
                scanned += 1
                guard scanned <= limits.entries else { throw CSModImportError.tooLarge }
                guard let parsed = try? CSLayout.parse(child.lastPathComponent), parsed.count == 1,
                      !child.lastPathComponent.hasPrefix(".") else { continue }
                let components = prefix + parsed
                guard (try? CSLayout.parse(components.joined(separator: "/"))) != nil else { continue }
                let values = try child.resourceValues(forKeys: Set(keys))
                if values.isSymbolicLink == true { continue }
                if values.isDirectory == true {
                    if child.lastPathComponent.lowercased() == "content" {
                        result.append(DroppedCandidate(relativePath: components.joined(separator: "/"), isArchive: false, components: components))
                    } else { try walk(child, components) }
                } else if values.isRegularFile == true && CSArchiveCursor.supported.contains(child.pathExtension.lowercased()) {
                    result.append(DroppedCandidate(relativePath: components.joined(separator: "/"), isArchive: true, components: components))
                }
            }
        }
        try walk(root, [])
        let seen = Set(result.map { $0.sourceID })
        guard seen.count == result.count else { throw CSModImportError.multiplePacks }
        return result.sorted { $0.relativePath < $1.relativePath }
    }
    public func prepareDroppedContent(_ candidate: DroppedCandidate,
                                      progress: ((CSImportStage) -> Void)? = nil) throws -> CSPreparedContentPack {
        var source = try documentsRoot()
        for name in candidate.components {
            source.appendPathComponent(name)
            let values = try source.resourceValues(forKeys: [.isSymbolicLinkKey])
            guard values.isSymbolicLink != true else { throw CSModImportError.unsafeAsset }
        }
        if !candidate.isArchive {
            let parent = source.deletingLastPathComponent()
            let siblings = try fm.contentsOfDirectory(atPath: parent.path)
            guard !siblings.contains(where: { ["code","meta","aoc"].contains($0.lowercased()) }) else { throw CSModImportError.unsafeAsset }
        }
        let ancestry = Array(candidate.components.dropLast())
        #if os(iOS) || os(macOS)
        var coordinatorError: NSError?
        var result: Result<CSPreparedContentPack, Error> = .failure(CSModImportError.ioFailure)
        NSFileCoordinator(filePresenter: nil).coordinate(readingItemAt: source, options: .withoutChanges, error: &coordinatorError) { url in
            result = Result { try self.prepare(url, ancestry: ancestry, sourceRelativePath: candidate.relativePath, progress: progress) }
        }
        if let error = coordinatorError { if case .success(let prepared) = result { discard(prepared) }; throw error }
        return try result.get()
        #else
        return try prepare(source, ancestry: ancestry, sourceRelativePath: candidate.relativePath, progress: progress)
        #endif
    }
    private func owns(_ candidate: CSPreparedContentPack) -> Bool {
        candidate.target == target && candidate.directory.deletingLastPathComponent().standardizedFileURL == installedRoot.standardizedFileURL &&
        candidate.directory.lastPathComponent == ".stage-" + candidate.id
    }
    public func discard(_ candidate: CSPreparedContentPack) {
        if owns(candidate) { try? fm.removeItem(at: candidate.directory) }
    }
    // Actual explicit picker workflow: inspect the already prepared private
    // data-only stage, never the external source after its transient grant.
    func assessPreparedContent(_ candidate: CSPreparedContentPack, checker: CSModCompatibilityChecker) throws -> CSCompatibilityDecision {
        guard owns(candidate), fm.fileExists(atPath: candidate.directory.path) else { throw CSModImportError.ioFailure }
        return try checker.assess(content: candidate.directory.appendingPathComponent("content", isDirectory: true), for: target)
    }
    // A selected compatible pack from another Files provider becomes a normal
    // app-owned Documents drop. Move this already copied private stage in the
    // same app filesystem; never change the user's original provider file.
    // Stable name+data+title identity avoids duplicates on identical reimport.
    // The actual scanner still validates it and installs immutable overlay data.
    func adoptPreparedAsDocumentsDrop(_ candidate: CSPreparedContentPack, confirmedTarget: Bool,
                                      checker: CSModCompatibilityChecker) throws -> String {
        guard owns(candidate), confirmedTarget, fm.fileExists(atPath: candidate.directory.path) else { throw CSModImportError.confirmationRequired }
        guard case .compatible = try assessPreparedContent(candidate, checker: checker) else { throw CSModImportError.unsafeAsset }
        guard try fm.contentsOfDirectory(atPath: candidate.directory.path) == ["content"] else { throw CSModImportError.unsafeAsset }
        let content = candidate.directory.appendingPathComponent("content", isDirectory: true)
        let digest = try treeDigest(content)
        let raw = candidate.name.utf8.filter { (48...57).contains($0) || (65...90).contains($0) || (97...122).contains($0) || [32,45,95].contains($0) }.prefix(44)
        let label = String(decoding: raw, as: UTF8.self).trimmingCharacters(in: .whitespacesAndNewlines)
        let clean = label.isEmpty ? "Content pack" : label
        let key = [target.titleID, target.version ?? "", candidate.name, digest].joined(separator: "\0")
        let suffix = SHA256.hash(data: Data(key.utf8)).prefix(12).map { String(format: "%02x", $0) }.joined()
        let folderName = clean + "-" + suffix
        let docs = try documentsRoot().standardizedFileURL
        let rootInfo = try docs.resourceValues(forKeys: [.isDirectoryKey, .isSymbolicLinkKey])
        guard rootInfo.isDirectory == true, rootInfo.isSymbolicLink != true else { throw CSModImportError.unsafeAsset }
        let parent = docs.appendingPathComponent("Imported Content Packs", isDirectory: true)
        if !fm.fileExists(atPath: parent.path) { try makePrivateDirectory(parent) }
        let parentInfo = try parent.resourceValues(forKeys: [.isDirectoryKey, .isSymbolicLinkKey])
        guard parentInfo.isDirectory == true, parentInfo.isSymbolicLink != true else { throw CSModImportError.unsafeAsset }
        let destination = parent.appendingPathComponent(folderName, isDirectory: true)
        if fm.fileExists(atPath: destination.path) {
            let info = try destination.resourceValues(forKeys: [.isDirectoryKey, .isSymbolicLinkKey])
            guard info.isDirectory == true, info.isSymbolicLink != true,
                  try fm.contentsOfDirectory(atPath: destination.path) == ["content"] else { throw CSModImportError.unsafeAsset }
            let existing = destination.appendingPathComponent("content", isDirectory: true)
            let existingInfo = try existing.resourceValues(forKeys: [.isDirectoryKey, .isSymbolicLinkKey])
            guard existingInfo.isDirectory == true, existingInfo.isSymbolicLink != true,
                  try treeDigest(existing) == digest, case .compatible = try checker.assess(content: existing, for: target) else {
                throw CSModImportError.changedDuringRead // never overwrite a user's Files folder
            }
            discard(candidate)
        } else {
            try fm.moveItem(at: candidate.directory, to: destination)
        }
        return Self.stableSourceID(["Imported Content Packs", folderName, "content"].joined(separator: "/"))
    }
    private func treeDigest(_ folder: URL) throws -> String {
        let input = try folderInputs(folder, contentOnly: true)
        let plan = try CSLayout.plan(input.map(\.record), title: target, fallbackName: "data", limits: limits)
        guard plan.files.count == input.count else { throw CSModImportError.unsafeAsset }
        let ordered = plan.files.sorted { $0.relative.joined(separator: "/").lowercased() <
                                          $1.relative.joined(separator: "/").lowercased() }
        var tree = SHA256()
        for file in ordered {
            let absolute = input[file.input]
            var hash = SHA256()
            var count: UInt64 = 0; var head = Data()
            try absolute.read { bytes in
                guard UInt64(bytes.count) <= file.size - count else { throw CSModImportError.changedDuringRead }
                if head.count < 16 { head.append(bytes.prefix(16 - head.count)); try CSLayout.checkMagic(head) }
                hash.update(data: bytes); count += UInt64(bytes.count)
            }
            guard count == file.size else { throw CSModImportError.changedDuringRead }
            tree.update(data: Data(file.relative.joined(separator: "/").lowercased().utf8))
            tree.update(data: Data([0]))
            tree.update(data: Data(String(count).utf8))
            tree.update(data: Data([0]))
            tree.update(data: Data(hash.finalize()))
        }
        return tree.finalize().map { String(format: "%02x", $0) }.joined()
    }
    // Serialized by the app's import coordinator. Imported output is not enabled.
    public func finish(_ candidate: CSPreparedContentPack, confirmedTarget: Bool,
                       converter: CSContentDataConverter? = nil,
                       checker: CSModCompatibilityChecker? = nil,
                       progress: ((CSImportStage) -> Void)? = nil) throws -> CSImportedContentPack {
        guard owns(candidate), fm.fileExists(atPath: candidate.directory.path) else { throw CSModImportError.ioFailure }
        guard !candidate.requiresTargetConfirmation || confirmedTarget else { throw CSModImportError.confirmationRequired }
        var installed = false
        defer { if !installed { discard(candidate) } }
        let content = candidate.directory.appendingPathComponent("content", isDirectory: true)
        progress?(.validating)
        let sourceHash = try treeDigest(content)
        if let converter = converter {
            guard !converter.identifier.isEmpty, !converter.version.isEmpty,
                  converter.identifier.utf8.count <= 64, converter.version.utf8.count <= 64,
                  !converter.identifier.utf8.contains(0), !converter.version.utf8.contains(0) else {
                throw CSModImportError.converterInvalid
            }
        }
        let locator = candidate.sourceRelativePath?.lowercased()
        let sourceID = locator.map(Self.stableSourceID)
        let key = [target.titleID, target.version ?? "", locator ?? candidate.name, sourceHash,
                   converter?.identifier ?? "", converter?.version ?? ""].joined(separator: "\0")
        let stableID = "pack-" + SHA256.hash(data: Data(key.utf8)).prefix(24).map { String(format: "%02x", $0) }.joined()
        let final = installedRoot.appendingPathComponent(stableID, isDirectory: true)
        if fm.fileExists(atPath: final.path) {
            let data = try Data(contentsOf: final.appendingPathComponent("manifest.json"))
            let cached = try JSONDecoder().decode(CSImportedContentPack.self, from: data)
            guard cached.schema == 1, cached.id == stableID, cached.targetTitleID == target.titleID,
                  cached.targetVersion == target.version, cached.sourceSHA256 == sourceHash,
                  cached.converterID == converter?.identifier, cached.converterVersion == converter?.version,
                  cached.sourceLocator == locator, cached.sourceID == sourceID else { throw CSModImportError.ioFailure }
            // Reuse immutable installed data without running its converter again.
            if let checker = checker {
                guard case .compatible = try checker.assess(content: final.appendingPathComponent("content"), for: target) else {
                    throw CSModImportError.converterInvalid
                }
            }
            return cached
        }
        if let converter = converter {
            progress?(.converting)
            try converter.convertContent(at: content, for: target, limits: limits)
        }
        if let checker = checker {
            guard case .compatible = try checker.assess(content: content, for: target) else {
                throw CSModImportError.converterInvalid
            }
        }
        // Converter output is checked again and becomes immutable installed data.
        let hash: String
        if converter == nil { hash = sourceHash } else { hash = try treeDigest(content) }
        guard try fm.contentsOfDirectory(atPath: candidate.directory.path) == ["content"] else {
            throw CSModImportError.converterInvalid
        }
        let manifest = CSImportedContentPack(schema: 1, id: stableID, name: candidate.name, targetTitleID: target.titleID,
            targetVersion: target.version, contentSHA256: hash, sourceSHA256: sourceHash,
            converterID: converter?.identifier, converterVersion: converter?.version,
            revisionUnverifiedApproved: confirmedTarget, sourceRelativePath: candidate.sourceRelativePath,
            sourceLocator: locator, sourceID: sourceID)
        let encoder = JSONEncoder(); encoder.outputFormatting = [.sortedKeys]
        try encoder.encode(manifest).write(to: candidate.directory.appendingPathComponent("manifest.json"), options: .atomic)
        guard !fm.fileExists(atPath: final.path) else { throw CSModImportError.ioFailure }
        progress?(.installing)
        try fm.moveItem(at: candidate.directory, to: final) // Same private parent, atomic publication.
        installed = true
        return manifest
    }
    // User has authorized automatic compatible drops. Host invokes this on the
    // serial import worker and schedules activation at a later title safe point.
    // The guest owns persistent opt-outs and rechecks them before activation.
    public func stageAutomaticDrop(_ dropped: DroppedCandidate, checker: CSModCompatibilityChecker,
                                   converter: CSContentDataConverter? = nil,
                                   optedOut: (String) -> Bool,
                                   progress: ((CSImportStage) -> Void)? = nil) throws -> CSAutoDropResult {
        let candidate = try prepareDroppedContent(dropped, progress: progress)
        let locator = dropped.relativePath.lowercased()
        let sourceID = Self.stableSourceID(locator)
        let content = candidate.directory.appendingPathComponent("content", isDirectory: true)
        var transferred = false
        defer { if !transferred { discard(candidate) } }
        let decision = try checker.assess(content: content, for: target)
        switch decision {
        case .compatible, .needsConversion:
            if case .needsConversion = decision, converter == nil {
                transferred = true
                return .pendingConfirmation(candidate)
            }
            let selectedConverter: CSContentDataConverter?
            if case .needsConversion = decision { selectedConverter = converter } else { selectedConverter = nil }
            let manifest = try finish(candidate, confirmedTarget: true, converter: selectedConverter, checker: checker, progress: progress)
            return .staged(pack: manifest, sourceID: sourceID, sourceLocator: locator, defaultEnable: !optedOut(sourceID))
        case .ambiguous:
            transferred = true
            return .pendingConfirmation(candidate)
        case .incompatible:
            return .unsupported
        }
    }

}
