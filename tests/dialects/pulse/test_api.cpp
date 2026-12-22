// Author: Jorge Echavarria
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Full repository test: link the real MQSSCIInterfaces, not the component
// harness.
#include "MQSSCIInterfaces/MQSSCompiler.h"

#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

int main(int argc, char **argv) {
  using namespace mqss::mqssci;
  if (argc != 2)
    return 2;
  std::ifstream input(argv[1]);
  if (!input)
    return 2;
  const std::string source((std::istreambuf_iterator<char>(input)),
                           std::istreambuf_iterator<char>());
  MQSSCompiler compiler;
  const CompilerOptions opts{NONE, QIRPULSE, false,
                             PulseReadoutContract{7e9, .05, 2e-6, true, true}};
  const auto direct = MQSSCompiler::compilePulseSource(source, opts);
  if (!direct || direct->find("!qir.pulse.waveforms") == std::string::npos ||
      direct->find("__quantum__qis__pulse__play__body") == std::string::npos) {
    std::cerr << "Pulse compiler did not export a pulse job\n";
    return 1;
  }
  if (compiler.compileSource(source, opts) != direct ||
      compiler.compile(argv[1], opts) != direct) {
    std::cerr << "In-memory, static, and file compiler routes differ\n";
    return 1;
  }

  auto detuned = source;
  const std::string frequency = "frequency_hz = 5.000000e+09 : f64";
  const auto location = detuned.find(frequency);
  if (location == std::string::npos)
    return 2;
  detuned.replace(location, frequency.size(),
                  "frequency_hz = 5.100000e+09 : f64");
  auto correction = opts;
  correction.pulse_drive_frequency_hz = 5e9;
  const auto uncorrected = compiler.compileSource(detuned, opts);
  if (!uncorrected || *uncorrected == *direct ||
      compiler.compileSource(detuned, correction) != direct) {
    std::cerr << "Explicit frequency transformation disagrees with baseline\n";
    return 1;
  }

  auto missing = opts;
  missing.pulse_contract.reset();
  auto gateVerification = opts;
  gateVerification.verify = true;
  if (compiler.compileSource(source, missing) ||
      compiler.compileSource(source, gateVerification) ||
      compiler.compileSource(source, "backend", {"rx"}, {}, opts) ||
      compiler.compileSource(source, "backend", {}, {{0, 1}}, opts) ||
      compiler.compileSource("module {}", opts)) {
    std::cerr << "Unsupported compiler options or source were accepted\n";
    return 1;
  }
  std::cout << "PASS full MQSSCompiler static, source, file, correction, and "
               "rejection paths\n";
}
