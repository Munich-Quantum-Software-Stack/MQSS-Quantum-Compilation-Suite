// Author: Jorge Echavarria
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#pragma once
#include "Passes/CodeGen/PulseToQIR.h"
namespace mlir {
class OpPassManager;
}
namespace mqss::mqssci::pipeline {
void PulseQIRConversionPipeline(
    mlir::OpPassManager &pm, PulseReadoutContract contract,
    llvm::raw_ostream &out, std::optional<double> targetDriveHz = std::nullopt);
}
