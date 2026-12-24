// swift-tools-version: 5.7
import PackageDescription
let package = Package(name:"PadControls", platforms:[.iOS(.v15)], products:[.library(name:"PadControls",targets:["PadControls"])], targets:[.target(name:"PadInputState"),.target(name:"PadControls",dependencies:["PadInputState"])])
