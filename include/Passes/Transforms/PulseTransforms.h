// Author: Jorge Echavarria
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#pragma once
#include "mlir/Pass/Pass.h"
namespace mqss::mqssci::opt {
std::unique_ptr<mlir::Pass> PulseFrequencyCorrectionPass();
std::unique_ptr<mlir::Pass> PulseFrequencyCorrectionPass(double targetHz);
#define GEN_PASS_DECL
#include "Passes/Pulse/PulseTransforms.h.inc"
#define GEN_PASS_REGISTRATION
#include "Passes/Pulse/PulseTransforms.h.inc"
} // namespace mqss::mqssci::opt
