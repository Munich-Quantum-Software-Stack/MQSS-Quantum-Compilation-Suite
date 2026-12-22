// Author: Jorge Echavarria
#include "Passes/CodeGen/PulseToQIR.h"
#ifdef MQSS_ENABLE_PULSE
#include "qrmci/PulseCompilation.h"
#endif
#include <llvm/Support/MemoryBuffer.h>
#include <llvm/Support/raw_ostream.h>
int main(int argc, char **argv) {
  if (argc != 2 && argc != 3) {
    llvm::errs() << "usage: native-pulse-test INPUT.mlir "
                    "[reject-contract|correct-drive]\n";
    return 2;
  }
  auto buf = llvm::MemoryBuffer::getFile(argv[1]);
  if (!buf)
    return 2;
  // Synthetic rehearsal only, not calibration. Explicit binding.
  bool correct = argc == 3 && llvm::StringRef(argv[2]) == "correct-drive";
  if (argc == 3 && !correct && llvm::StringRef(argv[2]) != "reject-contract")
    return 2;
  mqss::mqssci::PulseReadoutContract contract{7e9, .05, 2e-6,
                                              argc == 2 || correct, true};

#ifdef MQSS_ENABLE_PULSE
  auto lowered = mqss::qrmci::compilePulseSource(
      (*buf)->getBuffer().str(), contract,
      correct ? std::optional<double>(5e9) : std::nullopt);
#else
  auto lowered = mqss::mqssci::lowerPulseSource(
      (*buf)->getBuffer(), contract,
      correct ? std::optional<double>(5e9) : std::nullopt);
#endif
  if (!lowered)
    return 1;
  llvm::outs() << *lowered;
}
