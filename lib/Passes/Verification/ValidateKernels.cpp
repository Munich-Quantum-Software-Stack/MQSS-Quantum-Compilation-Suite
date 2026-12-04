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

#include "Passes/Verification/ValidateKernels.h"

#include "Passes/Analysis/DialectAnalysisSelector.h"
#include "mlir/IR/Diagnostics.h"

mlir::LogicalResult
mqss::mqssci::verify::validateKernels(mlir::ModuleOp module) {
  DialectAnalysisSelector selector(module);
  if (!selector.get()) {
    mlir::emitError(module.getLoc(), "ValidateKernels: module contains no "
                                     "Quake or Catalyst quantum ops");
    return mlir::failure();
  }

  auto &analysis = *selector.get();
  // The extractor has already emitted the reason, e.g. a Quake module with no
  // "cudaq-entrypoint" function.
  if (!analysis.isValid())
    return mlir::failure();

  if (analysis.getKernelDialectInfo().empty()) {
    mlir::emitError(module.getLoc(),
                    "ValidateKernels: module contains no quantum kernel");
    return mlir::failure();
  }

  return mlir::success();
}
