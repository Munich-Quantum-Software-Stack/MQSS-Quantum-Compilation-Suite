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

/** @file
 * @brief Input validation: checks that a module has a valid quantum kernel.
 */

#pragma once

#include "mlir/IR/BuiltinOps.h"
#include "mlir/Support/LogicalResult.h"

namespace mqss::mqssci::verify {

/// Checks that `module` contains a valid quantum kernel, using the same
/// dialect analysis the passes use (QuakeAnalysis or CatalystQuantumAnalysis).
/// Fails, with a diagnostic on the module, if the module has no Quake or
/// Catalyst quantum ops, the analysis is invalid (e.g. a Quake module with no
/// "cudaq-entrypoint" function; the extractor emits the reason), or no kernel
/// was found. Does not modify the module.
mlir::LogicalResult validateKernels(mlir::ModuleOp module);

} // namespace mqss::mqssci::verify
