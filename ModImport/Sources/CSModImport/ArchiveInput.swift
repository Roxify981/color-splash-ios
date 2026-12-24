import Foundation
import CSArchiveShim

struct CSArchiveItem: Equatable {
    let path: [String]
    let size: UInt64
    let directory: Bool
}
final class CSArchiveCursor {
    private let reader: OpaquePointer
    static let supported = ["zip", "rar", "7z"]
    init(_ url: URL) throws {
        let ext = url.pathExtension.lowercased()
        guard let kind = Self.supported.firstIndex(of: ext),
              let opened = url.path.withCString({ cs_archive_open($0, Int32(kind + 1)) }) else {
            throw CSModImportError.invalidLayout
        }
        reader = opened
    }
    deinit { cs_archive_close(reader) }
    func next() throws -> CSArchiveItem? {
        var path: UnsafePointer<CChar>?; var size: UInt64 = 0; var directory: Int32 = 0
        let result = cs_archive_next(reader, &path, &size, &directory)
        if result == 0 { return nil }
        guard result == 1, let path = path, let text = String(validatingUTF8: path) else {
            throw CSModImportError.unsafeAsset
        }
        return CSArchiveItem(path: try CSLayout.parse(text, directory: directory != 0), size: size, directory: directory != 0)
    }
    func skip() throws {
        guard cs_archive_skip(reader) == 0 else { throw CSModImportError.changedDuringRead }
    }
    func consume(_ callback: (Data) throws -> Void) throws {
        var buffer = [UInt8](repeating: 0, count: 128 * 1024)
        while true {
            let amount = buffer.withUnsafeMutableBytes { cs_archive_read(reader, $0.baseAddress, $0.count) }
            guard amount >= 0, amount <= Int64(buffer.count) else { throw CSModImportError.changedDuringRead }
            if amount == 0 { return }
            try callback(Data(buffer.prefix(Int(amount))))
        }
    }
}
