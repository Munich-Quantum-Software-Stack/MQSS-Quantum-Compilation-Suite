// Author: Jorge Echavarria
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "Passes/CodeGen/PulseToQIR.h"
#include "Passes/Pipelines/PulsePipeline.h"
#include "mlir/Dialect/Arith/IR/Arith.h"
#include "mlir/Dialect/Func/IR/FuncOps.h"
#include "mlir/Dialect/LLVMIR/LLVMDialect.h"
#include "mlir/IR/BuiltinOps.h"
#include "mlir/IR/DialectRegistry.h"
#include "mlir/IR/MLIRContext.h"
#include "mlir/IR/Verifier.h"
#include "mlir/Parser/Parser.h"
#include "mlir/Pass/PassManager.h"
#include "mlir/Target/LLVMIR/Dialect/Builtin/BuiltinToLLVMIRTranslation.h"
#include "mlir/Target/LLVMIR/Dialect/LLVMIR/LLVMToLLVMIRTranslation.h"

#include "llvm/Support/raw_ostream.h"
using namespace mlir;
namespace mqss::mqssci {
// Register source and target dialects against the compilation suite MLIR
// context.
void registerPulseDialects(DialectRegistry &r) {
  registerCudaqPulseDialect(r);
  r.insert<func::FuncDialect, arith::ArithDialect, LLVM::LLVMDialect>();
  registerBuiltinDialectTranslation(r);
  registerLLVMDialectTranslation(r);
}
// Parse and verify in a fresh context; never execute source IR.
std::optional<std::string>
lowerPulseSource(llvm::StringRef src, PulseReadoutContract c,
                 std::optional<double> targetDriveHz) {
  DialectRegistry registry;
  registerPulseDialects(registry);
  MLIRContext context(registry);
  auto module = parseSourceString<ModuleOp>(src, &context);
  if (!module || failed(verify(*module)))
    return {};
  std::string result;
  llvm::raw_string_ostream os(result);
  PassManager pm(&context);
  pipeline::PulseQIRConversionPipeline(pm, c, os, targetDriveHz);
  if (failed(pm.run(*module)))
    return {};
  return result;
}
} // namespace mqss::mqssci
