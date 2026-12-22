// Author: Jorge Echavarria
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "Passes/Analysis/PulseAnalysis.h"
#include "Passes/Transforms/PulseTransforms.h"
namespace mqss::mqssci::opt {
#define GEN_PASS_DEF_PULSEFREQUENCYCORRECTIONPASS
#include "Passes/Pulse/PulseTransforms.h.inc"
namespace {
// Delegate policy to the common analysis, which updates native IR through its
// adapter.
struct FrequencyCorrection final
    : impl::PulseFrequencyCorrectionPassBase<FrequencyCorrection> {
  using Base::Base;
  explicit FrequencyCorrection(double hz) { targetHz = hz; }
  void runOnOperation() override {
    auto &selector = getAnalysis<pulseanalysis::PulseAnalysisSelector>();
    if (!selector.get() || failed(pulseanalysis::correctDriveFrequency(
                               *selector.get(), targetHz))) {
      getOperation().emitError(
          "pulse frequency correction requires an unambiguous supported drive "
          "frame and explicit positive target");
      signalPassFailure();
    }
  }
};
} // namespace
std::unique_ptr<mlir::Pass> PulseFrequencyCorrectionPass() {
  return std::make_unique<FrequencyCorrection>();
}
std::unique_ptr<mlir::Pass> PulseFrequencyCorrectionPass(double hz) {
  return std::make_unique<FrequencyCorrection>(hz);
}
} // namespace mqss::mqssci::opt
