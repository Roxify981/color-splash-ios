// Device compile/link fixture only; no game, app bundle, or device execution.
import UIKit
import CSNativeInput
@main struct NativeInputSmoke {
    @MainActor static func main() {
        let coordinator = CSIOSInputCoordinator(gameView: UIView())
        coordinator.setGameInputActive(false)
        coordinator.shutdown()
    }
}
