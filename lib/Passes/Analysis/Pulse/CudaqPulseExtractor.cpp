// Author: Jorge Echavarria
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "Passes/Analysis/PulseAnalysis.h"
#include "cudaq-pulse/Dialect/Pulse/PulseAttrs.h"
#include "cudaq-pulse/Dialect/Pulse/PulseDialect.h.inc"
#include "cudaq-pulse/Dialect/Pulse/PulseEnums.h.inc"
#include "mlir/Bytecode/BytecodeOpInterface.h"
#include "mlir/Dialect/Arith/IR/Arith.h"
#include "mlir/Dialect/Func/IR/FuncOps.h"
#include "mlir/IR/DialectRegistry.h"
#include "mlir/IR/MLIRContext.h"
#include "mlir/IR/Verifier.h"
#include "mlir/Interfaces/ControlFlowInterfaces.h"
#include "mlir/Interfaces/SideEffectInterfaces.h"
#define GET_TYPEDEF_CLASSES
#include "cudaq-pulse/Dialect/Pulse/PulseTypes.h.inc"
#define GET_OP_CLASSES
#include "cudaq-pulse/Dialect/Pulse/PulseOps.h.inc"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numbers>
using namespace mlir;
namespace mqss::mqssci::pulseanalysis {
namespace {
// Fail closed on semantic attributes unknown to this adapter.
bool attrs(Operation *op, std::initializer_list<llvm::StringRef> permitted) {
  for (auto attr : op->getAttrs())
    if (std::find(permitted.begin(), permitted.end(),
                  attr.getName().strref()) == permitted.end())
      return false;
  return true;
}
bool positive(double x) { return std::isfinite(x) && x > 0; }
// The initial profile admits only static SSA constants.
std::optional<double> flt(Value v) {
  auto c = v.getDefiningOp<arith::ConstantOp>();
  if (!c)
    return {};
  auto a = dyn_cast<FloatAttr>(c.getValue());
  if (!a || !a.getType().isF64())
    return {};
  return a.getValueAsDouble();
}
std::optional<int64_t> integer(Value v) {
  auto c = v.getDefiningOp<arith::ConstantOp>();
  if (!c)
    return {};
  auto a = dyn_cast<IntegerAttr>(c.getValue());
  if (!a || !a.getType().isInteger(64))
    return {};
  return a.getInt();
}
// Native carrier frequencies are explicit SI values, not hardware channel IDs.
std::optional<double> frequency(Operation *op) {
  auto a = op->getAttrOfType<FloatAttr>("frequency_hz");
  if (!a || !a.getType().isF64() || !positive(a.getValueAsDouble()))
    return {};
  return a.getValueAsDouble();
}
template <typename Op> bool timing(Op op, int64_t start, int64_t length) {
  return op.getStartCycles() == start && op.getDurationCycles() == length &&
         op.getPeriodCycles().empty();
}
// Only this file knows NVIDIA Pulse operation classes.
class CudaqPulseAnalysis final : public PulseModuleAnalysis {
public:
  CudaqPulseAnalysis(PulseProgram p, Operation *drive, Operation *readout)
      : program(std::move(p)), frameOps{drive, readout} {}
  const PulseProgram &getProgram() const override { return program; }
  LogicalResult setFrameFrequency(Id id, double hz) override {
    if (id >= frameOps.size() || !positive(hz))
      return failure();
    auto *op = frameOps[id];
    op->setAttr("frequency_hz",
                FloatAttr::get(Float64Type::get(op->getContext()), hz));
    program.frames[id].frequencyHz = hz;
    return success();
  }

private:
  PulseProgram program;
  std::array<Operation *, 2> frameOps;
};
} // namespace
// Recognize, validate, and normalize the native graph before mutating or
// lowering.
std::unique_ptr<PulseModuleAnalysis> extractCudaqPulse(ModuleOp m) {
  auto fail = [&](StringRef reason) -> std::unique_ptr<PulseModuleAnalysis> {
    m.emitError(reason);
    return {};
  };
  if (!attrs(m, {"sym_name", "pulse.control_system", "pulse.quantum_system",
                 "pulse.param_names", "pulse.qudit_count"}))
    return fail("unsupported module attributes");
  auto ctl = pulse::controlSystemOf(m);
  auto qsys =
      m->getAttrOfType<pulse::QuantumSystemAttr>(pulse::kQuantumSystemAttr);
  auto count = m->getAttrOfType<IntegerAttr>("pulse.qudit_count");
  if (!ctl || !ctl.getLines().empty() || !ctl.getControllers().empty() ||
      ctl.getClockPeriodFsNumerator() <= 0 ||
      ctl.getClockPeriodFsDenominator() <= 0 || !qsys || !count ||
      count.getInt() != 1 || !qsys.getQuditFrequencyHz() ||
      qsys.getQuditFrequencyHz().size() != 1 || qsys.getLevelCounts() ||
      qsys.getAnharmonicityHz() || qsys.getT1Ns() || qsys.getT2Ns() ||
      qsys.getDriveScaleRadPerNs() || qsys.getStaticTerms())
    return fail("requires one qudit, explicit clock and no hardware/simulation "
                "timing modifiers");
  auto &body = *m.getBody();
  if (!llvm::hasSingleElement(body))
    return fail("requires exactly one function");
  auto f = dyn_cast<func::FuncOp>(body.front());
  if (!f || f.getName() != "main" || f.getNumArguments() || f.getNumResults() ||
      !llvm::hasSingleElement(f.getBody()) ||
      pulse::scheduleStateOf(f) != pulse::ScheduleState::Timed ||
      !attrs(f, {"sym_name", "function_type", "pulse.schedule_state"}))
    return fail("requires a timed, static, void main with one block");
  // Keep the native SSA graph as the source of truth. Collect only supported
  // declarations, and validate the ordered resource-consuming events below.
  Operation *q = nullptr, *d = nullptr, *r = nullptr, *g = nullptr,
            *square = nullptr, *durationOp = nullptr;
  SmallVector<Operation *, 8> events;
  auto unique = [](Operation *&slot, Operation *value) {
    if (slot)
      return false;
    slot = value;
    return true;
  };
  for (auto &op : f.getBody().front()) {
    if (auto c = dyn_cast<arith::ConstantOp>(op)) {
      if (!attrs(&op, {"value"}) || c->use_empty())
        return fail("unsupported/unused constant");
      continue;
    }
    bool ok = true;
    if (isa<pulse::QuditAllocOp>(op))
      ok = unique(q, &op);
    else if (isa<pulse::GetDriveLineOp>(op))
      ok = unique(d, &op);
    else if (isa<pulse::GetReadoutLineOp>(op))
      ok = unique(r, &op);
    else if (isa<pulse::GaussianPulseOp>(op))
      ok = unique(g, &op);
    else if (isa<pulse::SquarePulseOp>(op))
      ok = unique(square, &op);
    else if (isa<pulse::DurationFromIntOp>(op))
      ok = unique(durationOp, &op);
    else if (isa<pulse::DriveOp, pulse::WaitOp, pulse::SyncOp, pulse::ReadoutOp,
                 func::ReturnOp>(op))
      events.push_back(&op);
    else
      ok = false;
    if (!ok)
      return fail("unsupported or duplicate pulse declaration");
  }
  if (!q || !d || !r || !square || events.size() < 3 || events.size() > 6 ||
      !attrs(q, {"qudit"}) || cast<pulse::QuditAllocOp>(q).getQudit() != 0 ||
      !attrs(d, {"frequency_hz"}) || !attrs(r, {"frequency_hz"}) ||
      !attrs(square, {}) || d->getOperand(0) != q->getResult(0) ||
      r->getOperand(0) != q->getResult(0) ||
      !positive(qsys.getQuditFrequencyHz()[0]))
    return fail("unsupported declarations or qudit wiring");
  auto fd = frequency(d), fr = frequency(r);
  auto rc = integer(square->getOperand(0));
  auto ra = flt(square->getOperand(1)), ri = flt(square->getOperand(2));
  if (!fd || !fr || !rc || !ra || !ri || *rc <= 0 || !positive(*ra) ||
      *ra > 1 || *ri != 0.)
    return fail("invalid readout waveform or frame");
  auto seconds = [&](long double cycles) {
    return static_cast<double>(cycles * ctl.getClockPeriodFsNumerator() /
                               ctl.getClockPeriodFsDenominator() / 1e15L);
  };
  PulseProgram p;
  p.ports = {{0, PortKind::Drive, "drive_q0"},
             {1, PortKind::Readout, "readout_q0"}};
  p.frames = {{0, 0, *fd, 0.}, {1, 1, *fr, 0.}};
  // Waveform IDs represent actual source waveforms. Readout-only has no
  // Gaussian; the square stays in the semantic view, not in QIR play metadata.
  int64_t dc = 0;
  if (g) {
    auto cycles = integer(g->getOperand(0));
    auto amplitude = flt(g->getOperand(1)), sigma = flt(g->getOperand(2));
    if (!attrs(g, {}) || !cycles || *cycles <= 0 || !amplitude ||
        !positive(*amplitude) || *amplitude > 1 || !sigma ||
        !positive(*sigma) || *sigma > *cycles || !positive(seconds(*cycles)) ||
        !positive(seconds(*sigma)))
      return fail("invalid Gaussian waveform");
    dc = *cycles;
    p.waveforms.push_back({0, WaveformKind::Gaussian, *amplitude, 0.,
                           seconds(*sigma), seconds(dc)});
  }
  Id readoutWaveform = p.waveforms.size();
  p.waveforms.push_back(
      {readoutWaveform, WaveformKind::Square, *ra, *ri, 0., seconds(*rc)});
  if (!positive(seconds(*rc)))
    return fail("invalid readout duration");
  // Check exact integer-cycle scheduling, and the full linear SSA chain for
  // both drive line and tone. Reject stale tokens, gaps, and extra effects.
  Value line = d->getResult(0), tone = d->getResult(1);
  int64_t now = 0;
  unsigned plays = 0;
  bool waited = false;
  auto advance = [&](int64_t n) {
    if (n <= 0 || n > std::numeric_limits<int64_t>::max() - now)
      return false;
    now += n;
    return std::isfinite(seconds(now));
  };
  for (auto *op : ArrayRef<Operation *>(events).drop_back(3)) {
    if (auto play = dyn_cast<pulse::DriveOp>(op)) {
      if (!g || plays >= 2 ||
          !attrs(op,
                 {"start_cycles", "duration_cycles", "frame_phase_offset"}) ||
          op->getOperand(0) != line || op->getOperand(1) != g->getResult(0) ||
          op->getOperand(2) != tone || !timing(play, now, dc))
        return fail("unsupported drive timing, waveform or SSA wiring");
      // NVIDIA v0.1.0 folds the virtual phase shift into the next drive.
      // The restricted target supports an initial zero phase, and a single
      // +pi/2 logical rotation before the second drive, nothing else.
      if (auto phase = op->getAttr("frame_phase_offset")) {
        auto a = dyn_cast<FloatAttr>(phase);
        if (!a || !a.getType().isF64() || plays != 1 ||
            a.getValueAsDouble() != std::numbers::pi_v<double> / 2)
          return fail("unsupported folded drive phase");
        p.events.push_back({EventKind::ShiftPhase,
                            {0},
                            {},
                            {},
                            seconds(now),
                            0.,
                            AcquisitionKind::Other,
                            a.getValueAsDouble()});
      }
      p.events.push_back(
          {EventKind::Play, {0}, 0, {}, seconds(now), seconds(dc)});
      if (!advance(dc))
        return fail("drive timing overflow");
      line = op->getResult(0);
      tone = op->getResult(1);
      ++plays;
    } else if (auto wait = dyn_cast<pulse::WaitOp>(op)) {
      if (!durationOp || waited || plays != 1 || !attrs(durationOp, {}) ||
          !attrs(op, {"start_cycles", "duration_cycles"}) ||
          op->getOperand(0) != line ||
          op->getOperand(1) != durationOp->getResult(0) ||
          !durationOp->getResult(0).hasOneUse())
        return fail("wait must occur once between identical drives");
      auto n = integer(durationOp->getOperand(0));
      if (!n || *n <= 0 || !timing(wait, now, *n) || !positive(seconds(*n)))
        return fail("invalid static wait timing");
      p.events.push_back(
          {EventKind::Delay, {0}, {}, {}, seconds(now), seconds(*n)});
      if (!advance(*n))
        return fail("wait timing overflow");
      line = op->getResult(0);
      waited = true;
    } else
      return fail("unsupported operation before final sync/readout");
  }
  if ((g != nullptr) != (plays != 0) || (durationOp != nullptr) != waited ||
      (waited && plays != 2) ||
      (g && static_cast<unsigned>(std::distance(g->getResult(0).use_begin(),
                                                g->getResult(0).use_end())) !=
                plays))
    return fail("unused waveform, wait, or inconsistent drive sequence");
  auto *sync = events[events.size() - 3];
  auto *read = events[events.size() - 2];
  auto *ret = events.back();
  if (!isa<pulse::SyncOp>(sync) || !isa<pulse::ReadoutOp>(read) ||
      !isa<func::ReturnOp>(ret) || !attrs(sync, {}) || !attrs(ret, {}) ||
      !attrs(read, {"start_cycles", "duration_cycles", "mode"}) ||
      cast<pulse::ReadoutOp>(read).getMode() != pulse::ReadoutMode::IQ ||
      sync->getNumOperands() != 2 || sync->getNumResults() != 2 ||
      sync->getOperand(0) != line || sync->getOperand(1) != r->getResult(0) ||
      read->getOperand(0) != sync->getResult(1) ||
      read->getOperand(1) != square->getResult(0) ||
      read->getOperand(2) != r->getResult(1) ||
      !timing(cast<pulse::ReadoutOp>(read), now, *rc) ||
      !square->getResult(0).hasOneUse() || !advance(*rc))
    return fail("unsupported terminal synchronization, readout or timing");
  const auto readStart = seconds(now - *rc);
  p.events.push_back({EventKind::Synchronize, {0, 1}, {}, {}, readStart, 0.});
  p.events.push_back({EventKind::Acquire,
                      {1},
                      readoutWaveform,
                      0,
                      readStart,
                      seconds(*rc),
                      AcquisitionKind::IQ});
  return std::make_unique<CudaqPulseAnalysis>(std::move(p), d, r);
}
} // namespace mqss::mqssci::pulseanalysis
