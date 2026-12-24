// Compile/link a support-only executable; it is not an app and never runs in CI.
import PadControls
let profile = ControlProfile.defaults
precondition(!profile.bindings.isEmpty)
