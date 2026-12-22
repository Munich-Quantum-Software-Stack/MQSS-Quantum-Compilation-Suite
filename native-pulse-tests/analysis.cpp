// Author: Jorge Echavarria
#include "Passes/Analysis/PulseAnalysis.h"

#include <iostream>
using namespace mqss::mqssci::pulseanalysis;
struct TestAdapter : PulseModuleAnalysis {
  PulseProgram p;
  unsigned n = 0;
  bool reject = false;
  const PulseProgram &getProgram() const override { return p; }
  mlir::LogicalResult setFrameFrequency(Id id, double hz) override {
    if (reject)
      return mlir::failure();
    for (auto &f : p.frames)
      if (f.id == id) {
        f.frequencyHz = hz;
        ++n;
        return mlir::success();
      }
    return mlir::failure();
  }
};
int main() {
  TestAdapter a;
  a.p.ports = {{42, PortKind::Readout, "other"},
               {78, PortKind::Drive, "arbitrary"}};
  a.p.frames = {{11, 42, 7e9, 0.}, {19, 78, 5e9, 0.}};
  if (mlir::failed(correctDriveFrequency(a, 5.1e9)) || a.n != 1 ||
      a.p.frames[0].frequencyHz != 7e9 || a.p.frames[1].frequencyHz != 5.1e9)
    return 1;
  if (mlir::succeeded(correctDriveFrequency(a, -1)) || a.n != 1)
    return 2;
  a.reject = true;
  if (mlir::succeeded(correctDriveFrequency(a, 5.2e9)) || a.n != 1)
    return 3;
  a.reject = false;
  a.p.frames.push_back({23, 78, 5.3e9, 0.});
  if (mlir::succeeded(correctDriveFrequency(a, 5.4e9)) || a.n != 1)
    return 4;
  a.p.frames.clear();
  if (mlir::succeeded(correctDriveFrequency(a, 5.4e9)) || a.n != 1)
    return 5;
  std::cout
      << "5 common transformation tests passed (mock non-NVIDIA adapter)\n";
}
