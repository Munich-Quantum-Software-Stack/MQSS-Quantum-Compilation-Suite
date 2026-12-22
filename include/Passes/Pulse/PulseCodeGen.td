// Author: Jorge Echavarria
include "mlir/Pass/PassBase.td"
def PulseConversionPass : Pass<"convert-pulse-to-llvm", "mlir::ModuleOp"> {
  let summary = "Convert the supported static pulse graph to LLVM dialect";
  let constructor = "mqss::mqssci::codegen::PulseConversionPass()";
  let dependentDialects = ["mlir::LLVM::LLVMDialect"];
  let options = [
    Option<"frequencyHz","readout-hz","double","0.0","Approved readout frequency">,
    Option<"squareAmplitude","readout-amplitude","double","0.0","Approved square peak amplitude">,
    Option<"durationSeconds","readout-seconds","double","0.0","Approved acquisition duration">,
    Option<"classifiedBinaryReadout","classified-binary-readout","bool","false","Explicit classified binary acquisition contract">,
    Option<"identicalDriveAmplitudeConvention","identical-drive-amplitude","bool","false","Explicit identical drive-amplitude convention">
  ];
}
