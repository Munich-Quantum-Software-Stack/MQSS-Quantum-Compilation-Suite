// Author: Jorge Echavarria
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#pragma once
#include "mlir/IR/BuiltinOps.h"
#include "mlir/Support/LogicalResult.h"

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>
namespace mqss::mqssci::pulseanalysis {
// Units: SI seconds, Hz, rad, dimensionless peak-envelope amplitude.
// Relative port/frame IDs are logical and do not identify physical hardware.
using Id = uint64_t;
enum class PortKind { Drive, Readout };
enum class WaveformKind { Gaussian, Square };
enum class EventKind { Play, Delay, ShiftPhase, Synchronize, Acquire };
enum class AcquisitionKind { ClassifiedBinary, IQ, Other };
struct Port {
  Id id;
  PortKind kind;
  std::string name;
};
struct Frame {
  Id id;
  Id port;
  double frequencyHz;
  double phaseRad;
};
struct Waveform {
  Id id;
  WaveformKind kind;
  double amplitudeI, amplitudeQ, sigmaSeconds, durationSeconds;
};
struct Event {
  EventKind kind;
  std::vector<Id> frames;
  std::optional<Id> waveform;
  std::optional<Id> result;
  double startSeconds, durationSeconds;
  AcquisitionKind acquisition = AcquisitionKind::Other;
  // Relative logical frame rotation (rad); nonzero only for ShiftPhase.
  double phaseRad = 0.;
};
struct PulseProgram {
  std::vector<Port> ports;
  std::vector<Frame> frames;
  std::vector<Waveform> waveforms;
  std::vector<Event> events;
};
// An analysis view, not an intermediate dialect. Only adapters know source ops.
// A mutation must preserve the native IR and refresh the view.
class PulseModuleAnalysis {
public:
  virtual ~PulseModuleAnalysis() = default;
  virtual const PulseProgram &getProgram() const = 0;
  virtual mlir::LogicalResult setFrameFrequency(Id frame, double hz) = 0;
};
class PulseAnalysisSelector {
public:
  explicit PulseAnalysisSelector(mlir::Operation *op);
  PulseModuleAnalysis *get() { return impl.get(); }

private:
  std::unique_ptr<PulseModuleAnalysis> impl;
};
// Target policy is explicit and independent of the source dialect.
// Current demonstration requires a unique drive frame.
mlir::LogicalResult correctDriveFrequency(PulseModuleAnalysis &analysis,
                                          double targetHz);
std::unique_ptr<PulseModuleAnalysis> extractCudaqPulse(mlir::ModuleOp module);
} // namespace mqss::mqssci::pulseanalysis
