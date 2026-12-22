// Author: Jorge Echavarria
include "mlir/Pass/PassBase.td"
def PulseFrequencyCorrectionPass : Pass<"pulse-correct-frequency", "mlir::ModuleOp"> {
  let summary = "Set the unique logical drive frame to an explicitly selected frequency";
  let constructor = "mqss::mqssci::opt::PulseFrequencyCorrectionPass()";
  let options = [Option<"targetHz", "target-hz", "double", "0.0",
                        "Explicit target frequency in Hz (required)">];
}
