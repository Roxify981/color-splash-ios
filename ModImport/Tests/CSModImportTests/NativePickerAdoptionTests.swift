import XCTest
@testable import CSModImport

final class NativePickerAdoptionTests: XCTestCase {
    struct FixtureChecker: CSModCompatibilityChecker {
        func assess(content: URL, for target: CSTitleIdentity) throws -> CSCompatibilityDecision {
            let data = try Data(contentsOf: content.appendingPathComponent("fixture.gtx"))
            return data == Data([1, 2, 3]) ? .compatible : .incompatible
        }
    }
    func testPreparedPickerDataBecomesOneStableDocumentsDropWithoutOverwritingOriginal() throws {
        let fm = FileManager.default
        let root = fm.temporaryDirectory.appendingPathComponent(UUID().uuidString, isDirectory: true)
        defer { try? fm.removeItem(at: root) }
        let documents = root.appendingPathComponent("Documents", isDirectory: true)
        let content = root.appendingPathComponent("Original Pack/content", isDirectory: true)
        try fm.createDirectory(at: documents, withIntermediateDirectories: true)
        try fm.createDirectory(at: content, withIntermediateDirectories: true)
        let original = content.appendingPathComponent("fixture.gtx")
        try Data([1, 2, 3]).write(to: original)
        let title = try CSTitleIdentity(titleID: "000500001f600a00", version: "16")
        let store = try CSModPackStore(target: title, limits: .init(), installedRoot: root.appendingPathComponent("installed"), documentsRootOverride: documents)
        let checker = FixtureChecker()
        let prepared = try store.preparePickedContent(content.deletingLastPathComponent())
        XCTAssertThrowsError(try store.adoptPreparedAsDocumentsDrop(prepared, confirmedTarget: false, checker: checker))
        let id = try store.adoptPreparedAsDocumentsDrop(prepared, confirmedTarget: true, checker: checker)
        XCTAssertEqual(try Data(contentsOf: original), Data([1, 2, 3]))
        let afterFirst = try store.discoverDroppedContent()
        XCTAssertEqual(afterFirst.count, 1)
        XCTAssertEqual(afterFirst.first?.sourceID, id)
        let duplicate = try store.preparePickedContent(content.deletingLastPathComponent())
        XCTAssertEqual(try store.adoptPreparedAsDocumentsDrop(duplicate, confirmedTarget: true, checker: checker), id)
        XCTAssertEqual(try store.discoverDroppedContent().count, 1)
        let localDrop = afterFirst[0].relativePath.split(separator: "/").reduce(documents) { $0.appendingPathComponent(String($1)) }
        try Data([8, 8, 8]).write(to: localDrop.appendingPathComponent("fixture.gtx"))
        let another = try store.preparePickedContent(content.deletingLastPathComponent())
        defer { store.discard(another) }
        XCTAssertThrowsError(try store.adoptPreparedAsDocumentsDrop(another, confirmedTarget: true, checker: checker))
        XCTAssertEqual(try Data(contentsOf: localDrop.appendingPathComponent("fixture.gtx")), Data([8, 8, 8]))
        XCTAssertEqual(try Data(contentsOf: original), Data([1, 2, 3]))
    }
}
