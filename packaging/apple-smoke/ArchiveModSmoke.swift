// Device compile/link fixture only; no title, selected file or device execution.
import CSModImport
let id = try CSTitleIdentity(titleID: "0005000012345678")
precondition(id.titleID.count == 16)
let _ = CSIOSVerifiedCompatibilityChecker()
precondition(csIOSScanDroppedModsAtBoot(nil, 0) == false)
csIOSScheduleDroppedModsScan()
