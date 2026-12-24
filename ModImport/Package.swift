// swift-tools-version: 5.9
import PackageDescription
let package = Package(
    name: "CSModImport", platforms: [.macOS(.v12), .iOS(.v15)],
    products: [.library(name: "CSModImport", targets: ["CSModImport"])],
    targets: [
        .systemLibrary(name: "CLibArchive", pkgConfig: "libarchive", providers: [.brew(["libarchive"])]),
        .target(name: "CSArchiveShim", dependencies: ["CLibArchive"], publicHeadersPath: "include"),
        .target(name: "CSModImport", dependencies: ["CSArchiveShim"]),
        .testTarget(name: "CSModImportTests", dependencies: ["CSModImport"])
    ]
)
