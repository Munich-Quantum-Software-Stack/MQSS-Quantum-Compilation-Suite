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
 * @brief CUDA-Q Quake -> IQM JSON translation.
 * @details Wraps CUDA-Q's cudaq::translateToIQMJson in a module pass so it can
 * be the last step of a pass pipeline (MQSSCompiler's IQMJSON output and the
 * `--mlir-to-iqm-json` translation in mqss-translate). The pass only prints:
 * it writes the JSON program to the given stream and leaves the module
 * unchanged. It is not registered with mqss-opt.
 *
 * Every `quake.mz` must measure a single qubit: run
 * mqss::mqssci::opt::createExpandMeasurementsPass() first, since IQM JSON has
 * no "measure this whole register" instruction.
 */

#pragma once

#include "mlir/Pass/Pass.h"

#include "llvm/Support/raw_ostream.h"

#include <memory>

namespace mqss::mqssci::translation {

/// Creates the Quake -> IQM JSON pass, writing to llvm::outs().
std::unique_ptr<mlir::Pass> QuakeDialectToIQMJSONPass();

/// Creates the Quake -> IQM JSON pass, writing to `os`. `os` must outlive the
/// pass.
std::unique_ptr<mlir::Pass> QuakeDialectToIQMJSONPass(llvm::raw_ostream &os);

} // namespace mqss::mqssci::translation
