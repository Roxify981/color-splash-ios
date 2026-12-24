import XCTest
@testable import CSModImport

final class NativeCompatibilityPolicyTests: XCTestCase {
    func testCanonicalRevisionOnly() throws {
        let id = "000500001f600a00"
        XCTAssertEqual(try CSNativeCompatibilityBridgePolicy.version(CSTitleIdentity(titleID: id, version: "16")), 16)
        for version in [nil, "v16", "016", "+16", "4294967296", ""] as [String?] {
            XCTAssertThrowsError(try CSNativeCompatibilityBridgePolicy.version(CSTitleIdentity(titleID: id, version: version)))
        }
    }
    func testResultContractFailsClosed() throws {
        if case .compatible = try CSNativeCompatibilityBridgePolicy.decision(0) {} else { XCTFail("wrong result") }
        if case .needsConversion = try CSNativeCompatibilityBridgePolicy.decision(1) {} else { XCTFail("wrong result") }
        if case .ambiguous = try CSNativeCompatibilityBridgePolicy.decision(2) {} else { XCTFail("wrong result") }
        if case .incompatible = try CSNativeCompatibilityBridgePolicy.decision(3) {} else { XCTFail("wrong result") }
        XCTAssertThrowsError(try CSNativeCompatibilityBridgePolicy.decision(UInt32.max))
        XCTAssertThrowsError(try CSNativeCompatibilityBridgePolicy.decision(4))
    }
}
