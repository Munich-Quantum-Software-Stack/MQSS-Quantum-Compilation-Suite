// Author: Jorge Echavarria
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "Passes/Pipelines/PulsePipeline.h"

#include "Passes/CodeGen/PulseCodeGen.h"
#include "Passes/Transforms/PulseTransforms.h"
#include "mlir/Pass/PassManager.h"
namespace mqss::mqssci::pipeline {
// Preserve ordering: optional source transformation, lowering, then verified
// export.
void PulseQIRConversionPipeline(mlir::OpPassManager &pm, PulseReadoutContract c,
                                llvm::raw_ostream &out,
                                std::optional<double> targetDriveHz) {
  if (targetDriveHz)
    pm.addPass(opt::PulseFrequencyCorrectionPass(*targetDriveHz));
  pm.addPass(codegen::PulseConversionPass(c));
  pm.addPass(codegen::PulseLLVMIRExportPass(out));
}
} // namespace mqss::mqssci::pipeline
