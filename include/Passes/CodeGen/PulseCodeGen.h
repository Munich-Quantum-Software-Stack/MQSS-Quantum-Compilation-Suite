// Author: Jorge Echavarria
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#pragma once
#include "Passes/CodeGen/PulseToQIR.h"
namespace mqss::mqssci::codegen {
std::unique_ptr<mlir::Pass> PulseConversionPass();
std::unique_ptr<mlir::Pass> PulseConversionPass(PulseReadoutContract contract);
std::unique_ptr<mlir::Pass> PulseLLVMIRExportPass(llvm::raw_ostream &out);
#define GEN_PASS_DECL
#include "Passes/Pulse/PulseCodeGen.h.inc"
#define GEN_PASS_REGISTRATION
#include "Passes/Pulse/PulseCodeGen.h.inc"
} // namespace mqss::mqssci::codegen
