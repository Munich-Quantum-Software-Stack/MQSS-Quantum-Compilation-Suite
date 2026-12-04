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

// Benchmarks for MQSSCompiler. Built as the separate MQSSCIBenchmark
// executable, which ctest does not discover, so CI never runs it. Run it
// directly to see the results:
//
//   ./build/benchmarks/MQSSCIBenchmark
//
// Two metrics are reported per optimization level (O1, O2, O3):
//
//   1. Circuit depth, as defined by MQT Core's QuantumComputation::getDepth()
//      (every gate and measurement counts as one layer per qubit it touches;
//      barriers are ignored). Measured twice:
//        - logical depth: right after the optimization pipeline, before
//          mapping and native-gate decomposition. This isolates what the
//          O-pipelines themselves achieve.
//        - end-to-end depth: of the final compiled program for a real
//          52-qubit device. This adds SWAPs from routing and the expansion
//          into native gates, so it is always larger than the logical depth;
//          compare O1 against O3 here rather than against the input.
//   2. Compile time: wall-clock time of one full MQSSCompiler::compileSource()
//      call (parse, optimize, map, decompose, lower to OpenQASM 3), as the
//      median of kTimedRuns runs after one warm-up run.

#include "MQSSCIInterfaces/MQSSCompiler.h"
#include "Passes/Pipelines/Pipelines.h"
#include "Passes/Transforms/Dialects.h"
#include "Passes/Transforms/TransformPasses.h"
#include "ir/QuantumComputation.hpp"
#include "qasm3/Importer.hpp" // include root is include/mqt-core/

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iomanip>
#include <iostream>
#include <mlir/IR/BuiltinOps.h>
#include <mlir/IR/DialectRegistry.h>
#include <mlir/IR/MLIRContext.h>
#include <mlir/Parser/Parser.h>
#include <mlir/Pass/PassManager.h>
#include <optional>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace {

using Connectivity = std::vector<std::pair<std::uint32_t, std::uint32_t>>;
using mqss::mqssci::OptLevel;

// Path to tests/unittests/input, supplied by CMake. See the fixture's header
// comment for which O3 pass removes which part of the circuit.
const std::filesystem::path kO3RedundancyCircuit =
    MQSSCI_TEST_FIXTURE_DIR "/o3_redundancy.qke";

const std::filesystem::path kVbeAddrCircuit =
    MQSSCI_TEST_FIXTURE_DIR "/vbe_adder_3.qke";

// The 52-qubit LRZ device also used by
// MQSSCIInterfacesTest.TestsMappingAndTranspilationFor52QubitCircuit.
const std::vector<std::string> kNativeGates = {"id",      "measure", "r",
                                               "if_else", "reset",   "cz"};
const Connectivity k52QubitDevice = {
    {0, 1},   {0, 4},   {3, 2},   {3, 4},   {3, 9},   {5, 1},   {5, 4},
    {5, 6},   {5, 11},  {8, 2},   {8, 7},   {8, 9},   {10, 4},  {10, 9},
    {10, 11}, {10, 17}, {12, 6},  {12, 11}, {12, 13}, {12, 19}, {15, 7},
    {15, 14}, {15, 22}, {16, 9},  {16, 17}, {16, 24}, {18, 11}, {18, 17},
    {18, 19}, {18, 26}, {20, 13}, {20, 19}, {20, 28}, {21, 14}, {21, 22},
    {23, 22}, {23, 24}, {23, 31}, {25, 17}, {25, 24}, {25, 26}, {25, 32},
    {27, 19}, {27, 26}, {27, 28}, {27, 34}, {29, 28}, {29, 36}, {30, 22},
    {30, 31}, {30, 37}, {33, 26}, {33, 32}, {33, 34}, {33, 41}, {35, 28},
    {35, 34}, {35, 36}, {35, 43}, {38, 31}, {38, 37}, {38, 39}, {38, 44},
    {40, 32}, {40, 39}, {40, 41}, {40, 46}, {42, 34}, {42, 41}, {42, 43},
    {42, 48}, {45, 39}, {45, 44}, {45, 46}, {45, 49}, {47, 41}, {47, 46},
    {47, 48}, {47, 51}, {50, 46}, {50, 49}, {50, 51},
};

// Number of timed compileSource() runs per optimization level.
constexpr int kTimedRuns = 10;

std::string readFile(const std::filesystem::path &path) {
  std::ifstream file(path);
  std::stringstream buffer;
  buffer << file.rdbuf();
  return buffer.str();
}

const char *toString(OptLevel level) {
  switch (level) {
  case OptLevel::O1:
    return "O1";
  case OptLevel::O2:
    return "O2";
  case OptLevel::O3:
    return "O3";
  case OptLevel::NONE:
    return "NONE";
  }
  return "?";
}

// Percentage by which `after` is smaller than `before`; negative if it grew.
double reductionPercent(std::size_t before, std::size_t after) {
  if (before == 0)
    return 0.0;
  return 100.0 * (static_cast<double>(before) - static_cast<double>(after)) /
         static_cast<double>(before);
}

// Depth of `file` after the `level` optimization pipeline and, if
// `connectivity` is non-empty, qubit mapping onto it. No native-gate
// decomposition runs. OptLevel::NONE runs no optimization, giving the depth of
// the input circuit.
//
// This mirrors pmOptimize (and pmMap) in MQSSCompiler::compileImpl by calling
// the same mqss::mqssci::pipeline functions; keep the two in sync. The circuit
// is printed through QASMLoweringPipeline and read back into MQT Core, so its
// depth is computed exactly as for the end-to-end output.
std::size_t logicalDepth(const std::filesystem::path &file,
                         OptLevel level = OptLevel::NONE,
                         const Connectivity &connectivity = {}) {
  mlir::DialectRegistry registry;
  mqss::mqssci::opt::registerMQSSDialects(registry);
  mlir::MLIRContext ctx(registry);
  auto module = mlir::parseSourceFile<mlir::ModuleOp>(file.string(), &ctx);
  if (!module) {
    ADD_FAILURE() << "failed to parse " << file;
    return 0;
  }

  // A single pass manager, so mapping runs after the optimization pipeline,
  // in the same order as in compileImpl.
  mlir::PassManager pm(&ctx);
  switch (level) {
  case OptLevel::O1:
    mqss::mqssci::pipeline::O1(pm);
    break;
  case OptLevel::O2:
    mqss::mqssci::pipeline::O2(pm);
    break;
  case OptLevel::O3:
    mqss::mqssci::pipeline::O3(pm);
    break;
  case OptLevel::NONE:
    break;
  }
  if (!connectivity.empty())
    pm.addPass(mqss::mqssci::opt::CommonMappingPass(connectivity));

  std::string qasm;
  llvm::raw_string_ostream os(qasm);
  mqss::mqssci::pipeline::QASMLoweringPipeline(pm, /*qasm3=*/true, os);
  if (mlir::failed(pm.run(*module))) {
    ADD_FAILURE() << "pipeline " << toString(level) << " failed on " << file;
    return 0;
  }
  return qasm3::Importer::imports(qasm).getDepth();
}

struct EndToEndResult {
  std::size_t depth = 0;
  double medianMs = 0.0;
};

// Compiles `source` at `level` for the 52-qubit device to OpenQASM 3: one
// warm-up run (which pays for one-time initialization and is not timed), then
// kTimedRuns timed runs. Returns the depth of the compiled program and the
// median compile time.
EndToEndResult compileEndToEnd(const std::string &source, OptLevel level) {
  mqss::mqssci::MQSSCompiler compiler;
  const mqss::mqssci::CompilerOptions opts{
      .optimization_level = level,
      .result_format = mqss::mqssci::OPENQASM3,
  };

  std::optional<std::string> compiled =
      compiler.compileSource(source, "", kNativeGates, k52QubitDevice, opts);
  if (!compiled) {
    ADD_FAILURE() << "compileSource() returned nullopt at " << toString(level);
    return {};
  }

  std::vector<double> timesMs;
  timesMs.reserve(kTimedRuns);
  for (int run = 0; run < kTimedRuns; ++run) {
    const auto start = std::chrono::steady_clock::now();
    const std::optional<std::string> result =
        compiler.compileSource(source, "", kNativeGates, k52QubitDevice, opts);
    const auto end = std::chrono::steady_clock::now();
    EXPECT_TRUE(result.has_value());
    timesMs.push_back(
        std::chrono::duration<double, std::milli>(end - start).count());
  }
  std::sort(timesMs.begin(), timesMs.end());

  return {qasm3::Importer::imports(*compiled).getDepth(),
          timesMs[timesMs.size() / 2]};
}

// Benchmarks the effect of the O1/O2/O3 optimization pipelines on circuit
// depth, and the compile time of the full pipeline, for each input circuit
// compiled for the 52-qubit device. Prints one table per circuit with one row
// per optimization level. The assertions only check that O3 actually reduces
// depth, so a regression in the O3 pipeline fails the benchmark.
TEST(MQSSCIBenchmarkTest, MeasuresDepthReductionAndCompileTime) {

  for (auto input_circuit : {kO3RedundancyCircuit, kVbeAddrCircuit}) {
    const std::string source = readFile(input_circuit);
    ASSERT_FALSE(source.empty()) << "could not read " << input_circuit;

    const std::size_t inputDepth = logicalDepth(input_circuit, OptLevel::NONE);
    ASSERT_GT(inputDepth, 0U);

    std::cout
        << "\nCircuit: " << input_circuit.filename().string()
        << ", input depth (unoptimized) " << inputDepth << "\n"
        << "  logical    = after the optimization pipeline only "
           "(no mapping, no native-gate decomposition)\n"
        << "  end-to-end = after optimization, qubit mapping onto the "
           "52-qubit device and native-gate decomposition\n"
        << "  compile time = full compileSource() call, median of "
        << kTimedRuns << " runs\n\n"
        << "level | logical depth | logical reduction (vs input) "
           "| end-to-end depth | end-to-end reduction (vs O1) | compile time\n"
        << "------+---------------+------------------------------"
           "+------------------+------------------------------+-------------\n";

    std::size_t logicalO3 = 0;
    std::size_t endToEndO1 = 0;
    std::size_t endToEndO3 = 0;

    for (OptLevel level : {OptLevel::O1, OptLevel::O2, OptLevel::O3}) {
      const std::size_t logical = logicalDepth(input_circuit, level);
      const EndToEndResult e2e = compileEndToEnd(source, level);
      if (level == OptLevel::O1)
        endToEndO1 = e2e.depth;
      if (level == OptLevel::O3) {
        logicalO3 = logical;
        endToEndO3 = e2e.depth;
      }

      // Column widths match the header above.
      std::cout << std::fixed << std::setprecision(1) << std::left
                << std::setw(5) << toString(level) << " | " << std::right
                << std::setw(13) << logical << " | " << std::setw(27)
                << reductionPercent(inputDepth, logical) << "% | "
                << std::setw(16) << e2e.depth << " | " << std::setw(27)
                << reductionPercent(endToEndO1, e2e.depth) << "% | "
                << std::setw(9) << std::setprecision(3) << e2e.medianMs
                << " ms\n";
    }
    std::cout << "\n";

    EXPECT_LT(logicalO3, inputDepth)
        << "O3 no longer reduces the logical depth of " << input_circuit;
    EXPECT_LT(endToEndO3, endToEndO1)
        << "O3 no longer reduces the end-to-end depth compared to O1";
  }
}

} // namespace
