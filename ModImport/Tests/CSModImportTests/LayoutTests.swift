import Foundation
import XCTest
@testable import CSModImport

final class LayoutTests: XCTestCase {
    private let title = try! CSTitleIdentity(titleID: "0005000012345678", version: "1")
    func records(_ paths: [String]) throws -> [CSInputRecord] {
        try paths.map { CSInputRecord(path: try CSLayout.parse($0), size: 8) }
    }
    func testConventionalAndDirectPack() throws {
        let result = try CSLayout.plan(records(["wiiu/sdcafiine/0005000012345678/HD/content/model/file.gtx"]),
                                       title: title, fallbackName: "zip", limits: .init())
        XCTAssertEqual(result.files.first?.relative, ["model", "file.gtx"])
        XCTAssertEqual(result.name, "HD"); XCTAssertTrue(result.labelledTitle)
        let bare = try CSLayout.plan(records(["content/texture.dds"]), title: title, fallbackName: "HD", limits: .init())
        XCTAssertFalse(bare.labelledTitle)
    }
    func testInvalidPathAndExecutable() throws {
        XCTAssertThrowsError(try CSLayout.parse("content/../file"))
        XCTAssertThrowsError(try CSLayout.parse("/content/file"))
        XCTAssertThrowsError(try CSLayout.checkMagic(Data([0x7f, 0x45, 0x4c, 0x46])))
        XCTAssertThrowsError(try CSLayout.plan(records(["HD/content/bad.rpx"]), title: title, fallbackName: "HD", limits: .init()))
        XCTAssertThrowsError(try CSLayout.plan(records(["HD/content/good.gtx", "HD/aoc/data"]), title: title, fallbackName: "HD", limits: .init()))
    }
    func testConflictsAndLimits() throws {
        XCTAssertThrowsError(try CSLayout.plan(records(["content/A/item", "content/a/other"]), title: title, fallbackName: "A", limits: .init()))
        XCTAssertThrowsError(try CSLayout.plan(records(["content/a", "content/a/other"]), title: title, fallbackName: "A", limits: .init()))
        XCTAssertThrowsError(try CSLayout.plan(records(["content/a", "content/a"]), title: title, fallbackName: "A", limits: .init()))
        XCTAssertThrowsError(try CSLayout.plan(records(["content/a", "content/b"]), title: title, fallbackName: "A", limits: .init(totalBytes: 10)))
    }
    func testWrongTitleAndMultiPack() throws {
        XCTAssertThrowsError(try CSLayout.plan(records(["sdcafiine/0005000012345679/P/content/a"]), title: title, fallbackName: "A", limits: .init()))
        XCTAssertThrowsError(try CSLayout.plan(records(["A/content/a", "B/content/b"]), title: title, fallbackName: "A", limits: .init()))
    }
    func testAtomicLocalFolderInstall() throws {
        let fm = FileManager.default
        let root = fm.temporaryDirectory.appendingPathComponent(UUID().uuidString, isDirectory: true)
        defer { try? fm.removeItem(at: root) }
        let source = root.appendingPathComponent("HD/content", isDirectory: true)
        try fm.createDirectory(at: source, withIntermediateDirectories: true)
        try Data([0, 1, 2, 3]).write(to: source.appendingPathComponent("asset.gtx"))
        let store = try CSModPackStore(target: title, limits: .init(), installedRoot: root.appendingPathComponent("installed"))
        let candidate = try store.preparePickedContent(source.deletingLastPathComponent())
        XCTAssertTrue(candidate.requiresTargetConfirmation)
        XCTAssertThrowsError(try store.finish(candidate, confirmedTarget: false))
        let installed = try store.finish(candidate, confirmedTarget: true)
        let dir = store.installedRoot.appendingPathComponent(installed.id)
        XCTAssertEqual(try Data(contentsOf: dir.appendingPathComponent("content/asset.gtx")), Data([0, 1, 2, 3]))
        XCTAssertTrue(fm.fileExists(atPath: dir.appendingPathComponent("manifest.json").path))
        XCTAssertEqual(try fm.contentsOfDirectory(atPath: store.installedRoot.path), [installed.id])
        XCTAssertEqual(installed.sourceSHA256, installed.contentSHA256)
    }
    func testCacheUsesTrustedConverterOnce() throws {
        final class TestConverter: CSContentDataConverter {
            let identifier = "test-data-converter"; let version = "1"
            var calls = 0
            func convertContent(at directory: URL, for target: CSTitleIdentity, limits: CSImportLimits) throws {
                calls += 1
                try Data([9, 8, 7]).write(to: directory.appendingPathComponent("asset.gtx"))
            }
        }
        struct Checker: CSModCompatibilityChecker {
            func assess(content: URL, for target: CSTitleIdentity) throws -> CSCompatibilityDecision {
                try Data(contentsOf: content.appendingPathComponent("asset.gtx")) == Data([9, 8, 7])
                    ? .compatible : .needsConversion
            }
        }
        let fm = FileManager.default
        let root = fm.temporaryDirectory.appendingPathComponent(UUID().uuidString, isDirectory: true)
        defer { try? fm.removeItem(at: root) }
        let source = root.appendingPathComponent("HD/content", isDirectory: true)
        try fm.createDirectory(at: source, withIntermediateDirectories: true)
        try Data([1, 2, 3]).write(to: source.appendingPathComponent("asset.gtx"))
        let store = try CSModPackStore(target: title, limits: .init(), installedRoot: root.appendingPathComponent("installed"))
        let converter = TestConverter()
        let a = try store.finish(store.preparePickedContent(source), confirmedTarget: true, converter: converter, checker: Checker())
        let b = try store.finish(store.preparePickedContent(source), confirmedTarget: true, converter: converter, checker: Checker())
        XCTAssertEqual(a.id, b.id)
        XCTAssertEqual(converter.calls, 1)
        XCTAssertNotEqual(a.sourceSHA256, a.contentSHA256)
        XCTAssertEqual(try Data(contentsOf: source.appendingPathComponent("asset.gtx")), Data([1, 2, 3]))
        XCTAssertEqual(CSModPackStore.stableSourceID("HD/Content"), CSModPackStore.stableSourceID("hd/content"))
    }

}
