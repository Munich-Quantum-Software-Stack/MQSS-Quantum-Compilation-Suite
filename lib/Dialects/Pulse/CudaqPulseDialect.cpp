// Author: Jorge Echavarria
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "Passes/CodeGen/PulseToQIR.h"
#include "mlir/IR/Dialect.h"
#include "mlir/IR/DialectImplementation.h"
#include "mlir/IR/DialectRegistry.h"

// Generated dialect declarations require MLIR dialect definitions first.
#include "cudaq-pulse/Dialect/Pulse/PulseDialect.h.inc"
namespace mqss::mqssci {
void registerCudaqPulseDialect(mlir::DialectRegistry &registry) {
  registry.insert<pulse::PulseDialect>();
}
} // namespace mqss::mqssci
