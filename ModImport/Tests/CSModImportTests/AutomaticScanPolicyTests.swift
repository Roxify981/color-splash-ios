import XCTest
@testable import CSModImport

final class AutomaticScanPolicyTests: XCTestCase {
    func testCatalogBoundsAndLabels() {
        XCTAssertEqual(CSAutomaticScanPolicy.maximumCandidates, 32)
        XCTAssertEqual(CSAutomaticScanPolicy.candidateName(relativePath: "Folder/Nested/Blue/content", archive: false), "Blue")
        XCTAssertEqual(CSAutomaticScanPolicy.candidateName(relativePath: "Any/Blue.7z", archive: true), "Blue")
        XCTAssertEqual(CSAutomaticScanPolicy.candidateName(relativePath: "content", archive: false), "Content pack")
        XCTAssertEqual(CSAutomaticScanPolicy.catalogName(String(repeating: "a", count: 100)).utf8.count, 63)
        XCTAssertEqual(CSAutomaticScanPolicy.catalogName("/\\\n"), "Content pack")
    }
    func testFailureStatuses() {
        XCTAssertEqual(CSAutomaticScanPolicy.failureStatus(CSModImportError.wrongTitle), 2)
        XCTAssertEqual(CSAutomaticScanPolicy.failureStatus(CSModImportError.unsafeAsset), 2)
        XCTAssertEqual(CSAutomaticScanPolicy.failureStatus(CSModImportError.multiplePacks), 3)
        XCTAssertEqual(CSAutomaticScanPolicy.failureStatus(CSModImportError.confirmationRequired), 3)
        XCTAssertEqual(CSAutomaticScanPolicy.failureStatus(CSModImportError.changedDuringRead), 4)
        XCTAssertEqual(CSAutomaticScanPolicy.failureStatus(CSModImportError.tooLarge), 4)
    }
}
