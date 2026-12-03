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

#include "Passes/CodeGen/CodeGenPasses.h"
#include "Passes/Pipelines/Pipelines.h"
#include "Passes/Transforms/TransformPasses.h"

#include <llvm/ADT/StringRef.h>
#include <llvm/Support/raw_ostream.h>
#include <string>

using namespace mlir;

void mqss::mqssci::pipeline::O1(mlir::OpPassManager &pm) {
  pm.addPass(createCSEPass());
  pm.addPass(createCanonicalizerPass());
}

void mqss::mqssci::pipeline::O2(mlir::OpPassManager &pm) {

  // MQSS MLIR Passes
  CommonGateCancellationPassOptions CancelOpts;
  CommonCommutePassOptions CommuteOpts;
  CancelOpts.mode = "CancelGate";
  CommuteOpts.mode = "CX-RX";

  pm.addPass(opt::CommonGateCancellationPass(CancelOpts));
  pm.addPass(opt::CommonCommutePass(CommuteOpts));

  // Standard MLIR Passes
  pm.addPass(createCSEPass());
  pm.addPass(createCanonicalizerPass());
}

void mqss::mqssci::pipeline::O3(mlir::OpPassManager &pm) {
  // Canonicalize rotation angles into [0, 2pi) so that rz(2pi), rx(-4pi), ...
  // become literal zero rotations that CancelNullRotation can see.
  pm.addPass(opt::CommonNormalizeArgAnglePass());

  CommonGateCancellationPassOptions CancelNull;
  CancelNull.mode = "CancelNullRotation";
  CommonGateCancellationPassOptions CancelPairs;
  CancelPairs.mode = "CancelGate";

  // Push single-qubit gates *leftward* past CX (CX;G -> G;CX). All three use
  // the same direction on purpose: mixing CX-X with X-CX would undo each
  // other's work. Clustering 1q gates on one side of CX is what exposes
  // new adjacent pairs for CancelGate.
  const char *commuteModes[] = {"CX-RX", "CX-X", "CX-Z"};

  // Pattern reductions: 3 gates -> 1 (HZH, HXH) and 2 -> 1 (S/S† with Z).
  const char *reductionModes[] = {"HZHToX", "HXHToZ", "SAdjZToS", "SZToSAdj"};

  // Two rounds: commuting and reducing create new cancellation
  // opportunities, which the second round picks up.
  for (int round = 0; round < 2; ++round) {
    pm.addPass(opt::CommonGateCancellationPass(CancelNull));
    for (const char *mode : reductionModes) {
      CommonReductionPassOptions o;
      o.mode = mode;
      pm.addPass(opt::CommonReductionPass(o));
    }
    for (const char *mode : commuteModes) {
      CommonCommutePassOptions o;
      o.mode = mode;
      pm.addPass(opt::CommonCommutePass(o));
    }
    pm.addPass(opt::CommonGateCancellationPass(CancelPairs));
  }

  pm.addPass(createCSEPass());
  pm.addPass(createCanonicalizerPass());
}

void mqss::mqssci::pipeline::CatalystQIRConversionPipeline(
    mlir::OpPassManager &pm, llvm::raw_ostream &os) {

  pm.addPass(createSymbolDCEPass());
  pm.addPass(codegen::QuantumConversionPass());
  pm.addPass(mqss::mqssci::codegen::LLVMDialectToLLVMIRPass(os));
}

void mqss::mqssci::pipeline::QIRConversionPipeline(mlir::OpPassManager &pm,
                                                   const std::string &convertTo,
                                                   llvm::raw_ostream &os) {

  addQIRConversionPipeline(pm, convertTo);
  // pm.addPass(cudaq::opt::createReturnToOutputLog(opts));
  //  pm.addPass(createConvertMathToFuncs());
  pm.addPass(createSymbolDCEPass());
  pm.addPass(cudaq::opt::createCCToLLVM());
  pm.addPass(mqss::mqssci::codegen::LLVMDialectToLLVMIRPass(os));
}

void mqss::mqssci::pipeline::QASMLoweringPipeline(mlir::OpPassManager &pm,
                                                  bool qasm3,
                                                  llvm::raw_ostream &os) {
  // Remove what the QASM printer cannot express before translating.
  pm.addPass(createCSEPass());
  pm.addPass(createCanonicalizerPass()); // folds angles, trivial scf.for/if
  pm.addPass(mqss::mqssci::codegen::MLIRToQASMPass(os, qasm3));
}
