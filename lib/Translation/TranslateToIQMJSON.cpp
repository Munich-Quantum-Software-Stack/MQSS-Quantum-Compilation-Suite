/* This code and any associated documentation is provided "as is"

Copyright 2024 Munich Quantum Software Stack Project

Licensed under the Apache License, Version 2.0 with LLVM Exceptions (the
"License"); you may not use this file except in compliance with the License.
You may obtain a copy of the License at

https://github.com/Munich-Quantum-Software-Stack/MQSS-Quantum-Compilation-Suite/blob/develop/LICENSE

Unless required by applicable law or agreed to in writing, software
distributed under the License is distributed on an "AS IS" BASIS, WITHOUT
WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied. See the
License for the specific language governing permissions and limitations under
the License.

SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
*/

#include "Translation/QuakeToIQMJSON.h"
#include "Utils/DebugUtils.h"
#include "cudaq/Optimizer/CodeGen/IQMJsonEmitter.h"
#include "mlir/IR/BuiltinOps.h"
#include "mlir/IR/Diagnostics.h"
#include "mlir/Pass/Pass.h"

namespace {

// Not generated from a .td file: this pass is only ever added to a pipeline
// programmatically, never registered with mqss-opt, so a hand-written
// PassWrapper is enough.
struct QuakeDialectToIQMJSON
    : public mlir::PassWrapper<QuakeDialectToIQMJSON,
                               mlir::OperationPass<mlir::ModuleOp>> {
  MLIR_DEFINE_EXPLICIT_INTERNAL_INLINE_TYPE_ID(QuakeDialectToIQMJSON)

  QuakeDialectToIQMJSON() = default;
  explicit QuakeDialectToIQMJSON(llvm::raw_ostream &os) : os(os) {}

  llvm::StringRef getArgument() const final { return "quake-to-iqm-json"; }
  llvm::StringRef getDescription() const final {
    return "Translate a Quake module to IQM's JSON format";
  }

  void runOnOperation() override {
    MQSS_DEBUG("\n[Applying Pass: QuakeDialectToIQMJSON]\n");
    mlir::ModuleOp module = getOperation();
    if (mlir::failed(cudaq::translateToIQMJson(module, os))) {
      mlir::emitError(module->getLoc(),
                      "QuakeToIQMJSON: Failed to translate Quake to IQM JSON");
      signalPassFailure();
      return;
    }
    // Printing only; the module itself is unchanged.
    markAllAnalysesPreserved();
  }

private:
  llvm::raw_ostream &os = llvm::outs();
};

} // namespace

std::unique_ptr<mlir::Pass>
mqss::mqssci::translation::QuakeDialectToIQMJSONPass() {
  return std::make_unique<QuakeDialectToIQMJSON>();
}

std::unique_ptr<mlir::Pass>
mqss::mqssci::translation::QuakeDialectToIQMJSONPass(llvm::raw_ostream &os) {
  return std::make_unique<QuakeDialectToIQMJSON>(os);
}
