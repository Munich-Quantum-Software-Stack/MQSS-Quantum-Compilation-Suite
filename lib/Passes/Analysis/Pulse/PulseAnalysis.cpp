// Author: Jorge Echavarria
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "Passes/Analysis/PulseAnalysis.h"

#include <cmath>
using namespace mlir;
namespace mqss::mqssci::pulseanalysis {
// Select a typed adapter only when the source module is recognized.
PulseAnalysisSelector::PulseAnalysisSelector(Operation *op) {
  auto m = dyn_cast<ModuleOp>(op);
  if (!m)
    return;
  bool pulse = false, gate = false;
  m.walk([&](Operation *o) {
    auto ns = o->getName().getDialectNamespace();
    pulse |= ns == "pulse";
    gate |= ns == "quake" || ns == "quantum";
  });
  if (pulse && !gate)
    impl = extractCudaqPulse(m);
}
// Change exactly the unique drive frame, leaving readout untouched.
LogicalResult correctDriveFrequency(PulseModuleAnalysis &analysis, double hz) {
  if (!std::isfinite(hz) || hz <= 0)
    return failure();
  const auto &p = analysis.getProgram();
  std::optional<Id> id;
  for (auto &frame : p.frames)
    for (auto &port : p.ports)
      if (frame.port == port.id && port.kind == PortKind::Drive) {
        if (id)
          return failure(); // never guess which frame(s) to correct
        id = frame.id;
      }
  return id ? analysis.setFrameFrequency(*id, hz) : failure();
}
} // namespace mqss::mqssci::pulseanalysis
