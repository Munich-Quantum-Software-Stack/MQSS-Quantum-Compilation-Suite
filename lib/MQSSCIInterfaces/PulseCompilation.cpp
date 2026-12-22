// Author: Jorge Echavarria
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "MQSSCIInterfaces/MQSSCompiler.h"

#include <llvm/Support/raw_ostream.h>
// Library entry point preserves the explicit pulse contract and opt-in target.
namespace mqss::mqssci {
std::optional<std::string>
MQSSCompiler::compilePulseSource(const std::string &source,
                                 const CompilerOptions &opts) {
  if (opts.result_format != QIRPULSE || !opts.pulse_contract ||
      opts.optimization_level != NONE || opts.verify) {
    llvm::errs() << "Pulse compilation requires QIRPULSE, NONE, explicit pulse "
                    "contract; gate equivalence verification is unavailable.\n";
    return std::nullopt;
  }
#ifdef MQSS_ENABLE_PULSE
  return lowerPulseSource(source, *opts.pulse_contract,
                          opts.pulse_drive_frequency_hz);
#else
  llvm::errs() << "MQSS native pulse support was disabled at build time.\n";
  return std::nullopt;
#endif
}
} // namespace mqss::mqssci
