// Author: Jorge Echavarria
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "Translation/PulseTranslation.h"

#include "Passes/CodeGen/PulseCodeGen.h"
#include "mlir/Pass/PassManager.h"
#include "mlir/Tools/mlir-translate/Translation.h"
namespace mqss::mqssci::translation {
void registerPulseTranslations() {
  static mlir::TranslateFromMLIRRegistration qirPulse(
      "llvm-dialect-to-qir-pulse",
      "Export pulse-lowered LLVM dialect as draft QIR Pulse",
      [](mlir::Operation *op, llvm::raw_ostream &out) -> mlir::LogicalResult {
        mlir::PassManager pm(op->getContext());
        pm.addPass(codegen::PulseLLVMIRExportPass(out));
        return pm.run(op);
      },
      registerPulseDialects);
}
} // namespace mqss::mqssci::translation
