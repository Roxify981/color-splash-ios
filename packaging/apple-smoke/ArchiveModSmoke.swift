// Compile/link a support-only executable; no selected file, game or mods.
import CSModImport
let id = try CSTitleIdentity(titleID: "0005000012345678")
precondition(id.titleID.count == 16)
