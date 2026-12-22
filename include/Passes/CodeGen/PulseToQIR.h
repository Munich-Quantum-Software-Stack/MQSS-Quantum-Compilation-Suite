// Author: Jorge Echavarria
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#pragma once
#include <llvm/ADT/StringRef.h>
#include <memory>
#include <mlir/Pass/Pass.h>
#include <optional>
#include <string>
namespace llvm {
class raw_ostream;
}
namespace mlir {
class DialectRegistry;
}
namespace mqss::mqssci {
/// Explicit semantic contract, not device calibration or execution approval.
/// A QIR acquire must realize the given excitation and classified readout.
/// Drive amplitude is peak envelope in the same units on both sides.
struct PulseReadoutContract {
  double frequencyHz = 0;
  double squareAmplitude = 0;
  double durationSeconds = 0;
  bool classifiedBinaryReadout = false;
  bool identicalDriveAmplitudeConvention = false;
};
void registerCudaqPulseDialect(mlir::DialectRegistry &registry);
void registerPulseDialects(mlir::DialectRegistry &registry);
/// Separate, native MLIR pipeline for the static pulse-demo subset.
std::optional<std::string>
lowerPulseSource(llvm::StringRef source, PulseReadoutContract contract,
                 std::optional<double> targetDriveHz = std::nullopt);
} // namespace mqss::mqssci
