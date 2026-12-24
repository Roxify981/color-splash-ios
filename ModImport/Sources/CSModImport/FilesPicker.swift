#if os(iOS)
import Foundation
import UIKit
import UniformTypeIdentifiers

// Retain this controller for the lifetime of the in-game settings route. It has
// no start-up hook and is only presented by an explicit Import Mods action.
public final class CSModFilesPicker: NSObject, UIDocumentPickerDelegate {
    private let store: CSModPackStore
    private let worker = DispatchQueue(label: "ColorSplash.ContentPackImport", qos: .utility)
    private weak var presenter: UIViewController?
    private var busy = false
    private var completion: ((Result<CSPreparedContentPack, Error>) -> Void)?
    private var progress: ((CSImportStage) -> Void)?
    public init(store: CSModPackStore) { self.store = store }
    // Main thread only; the caller retains the settings lifecycle and routes
    // completion to the generation-gated authentic guest settings menu.
    public func presentImport(from viewController: UIViewController,
                              progress: ((CSImportStage) -> Void)? = nil,
                              completion: @escaping (Result<CSPreparedContentPack, Error>) -> Void) {
        guard !busy, viewController.presentedViewController == nil else {
            completion(.failure(CSModImportError.ioFailure)); return
        }
        busy = true; presenter = viewController; self.completion = completion; self.progress = progress
        var types: [UTType] = [.zip, .folder, .archive]
        for ext in ["rar", "7z"] { if let type = UTType(filenameExtension: ext) { types.append(type) } }
        let picker = UIDocumentPickerViewController(forOpeningContentTypes: types, asCopy: false)
        picker.allowsMultipleSelection = false; picker.delegate = self
        viewController.present(picker, animated: true)
    }
    private func emitProgress(_ stage: CSImportStage) {
        DispatchQueue.main.async { [weak self] in self?.progress?(stage) }
    }
    private func complete(_ result: Result<CSPreparedContentPack, Error>) {
        let callback = completion; completion = nil; progress = nil; busy = false
        callback?(result)
    }
    public func documentPickerWasCancelled(_ controller: UIDocumentPickerViewController) {
        complete(.failure(CSModImportError.cancelled))
    }
    public func documentPicker(_ controller: UIDocumentPickerViewController, didPickDocumentsAt urls: [URL]) {
        guard busy, urls.count == 1, let source = urls.first, source.isFileURL else {
            complete(.failure(CSModImportError.invalidLayout)); return
        }
        worker.async { [self] in
            let scoped = source.startAccessingSecurityScopedResource()
            defer { if scoped { source.stopAccessingSecurityScopedResource() } }
            let home = URL(fileURLWithPath: NSHomeDirectory()).standardizedFileURL.path
            let local = source.standardizedFileURL.path.hasPrefix(home + "/")
            guard scoped || local else {
                DispatchQueue.main.async { self.complete(.failure(CSModImportError.accessDenied)) }; return
            }
            var coordinationError: NSError?
            var result: Result<CSPreparedContentPack, Error> = .failure(CSModImportError.ioFailure)
            let coordinator = NSFileCoordinator(filePresenter: nil)
            coordinator.coordinate(readingItemAt: source, options: .withoutChanges, error: &coordinationError) { url in
                result = Result { try self.store.preparePickedContent(url, progress: self.emitProgress) }
            }
            if coordinationError != nil, case .success(let staged) = result { self.store.discard(staged) }
            let prepared = coordinationError.map { Result<CSPreparedContentPack, Error>.failure($0) } ?? result
            DispatchQueue.main.async { self.complete(prepared) }
        }
    }
}
#endif
