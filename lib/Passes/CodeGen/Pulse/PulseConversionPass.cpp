// Author: Jorge Echavarria
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "Passes/Analysis/PulseAnalysis.h"
#include "Passes/CodeGen/PulseCodeGen.h"
#include "mlir/Conversion/LLVMCommon/ConversionTarget.h"
#include "mlir/Dialect/Func/IR/FuncOps.h"
#include "mlir/Dialect/LLVMIR/LLVMDialect.h"
#include "mlir/IR/Verifier.h"
#include "mlir/Transforms/DialectConversion.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
using namespace mlir;
using namespace mqss::mqssci::pulseanalysis;
namespace mqss::mqssci::codegen {
#define GEN_PASS_DEF_PULSECONVERSIONPASS
#include "Passes/Pulse/PulseCodeGen.h.inc"
namespace {
bool positive(double x) { return std::isfinite(x) && x > 0; }
// The common view is source-dialect independent. This target intentionally
// admits one readout and zero, one, or two equal Gaussian drives, with at
// most one intervening delay and one +pi/2 logical frame shift.
struct StaticShape {
  unsigned plays = 0;
  double amplitude = 0., sigma = 0., duration = 0., delay = 0., phase = 0.;
};
bool sameTime(double a, double b) {
  // Native adapters check integer-cycle timing exactly. Allow only the
  // floating-point summation roundoff introduced by SI unit conversion.
  return std::isfinite(a) && std::isfinite(b) &&
         std::abs(a - b) <= 8 * std::numeric_limits<double>::epsilon() *
                                std::max(std::abs(a), std::abs(b));
}
std::optional<StaticShape> checkProfile(const PulseProgram &p,
                                        PulseReadoutContract c) {
  if (!c.classifiedBinaryReadout || !c.identicalDriveAmplitudeConvention ||
      !positive(c.frequencyHz) || !positive(c.squareAmplitude) ||
      !positive(c.durationSeconds) || p.ports.size() != 2 ||
      p.frames.size() != 2 || p.waveforms.empty() || p.waveforms.size() > 2 ||
      p.events.size() < 2 || p.events.size() > 6)
    return {};
  const auto &d = p.frames[0], &r = p.frames[1];
  if (p.ports[0].id != 0 || p.ports[1].id != 1 ||
      p.ports[0].kind != PortKind::Drive ||
      p.ports[1].kind != PortKind::Readout || p.ports[0].name != "drive_q0" ||
      p.ports[1].name != "readout_q0" || d.id != 0 || r.id != 1 ||
      d.port != 0 || r.port != 1 || !positive(d.frequencyHz) ||
      r.frequencyHz != c.frequencyHz || d.phaseRad != 0 || r.phaseRad != 0)
    return {};
  StaticShape shape;
  const bool hasGaussian = p.waveforms.size() == 2;
  if (hasGaussian) {
    const auto &g = p.waveforms.front();
    if (g.id != 0 || g.kind != WaveformKind::Gaussian ||
        !positive(g.amplitudeI) || g.amplitudeI > 1 || g.amplitudeQ != 0 ||
        !positive(g.sigmaSeconds) || !positive(g.durationSeconds) ||
        g.sigmaSeconds > g.durationSeconds)
      return {};
    shape.amplitude = g.amplitudeI;
    shape.sigma = g.sigmaSeconds;
    shape.duration = g.durationSeconds;
  }
  const auto &s = p.waveforms.back();
  if (s.id != static_cast<Id>(hasGaussian) || s.kind != WaveformKind::Square ||
      s.amplitudeI != c.squareAmplitude || s.amplitudeQ != 0 ||
      s.sigmaSeconds != 0 || s.durationSeconds != c.durationSeconds)
    return {};
  double cursor = 0.;
  // Verify exact effect order before converting any source operation.
  for (const auto &event : ArrayRef<Event>(p.events).drop_back(2)) {
    if (event.frames != std::vector<Id>{0} || event.result ||
        event.acquisition != AcquisitionKind::Other ||
        !sameTime(event.startSeconds, cursor))
      return {};
    switch (event.kind) {
    case EventKind::Play:
      if (!hasGaussian || shape.plays == 2 || event.waveform != 0 ||
          event.phaseRad != 0 || event.durationSeconds != shape.duration)
        return {};
      ++shape.plays;
      cursor += shape.duration;
      break;
    case EventKind::Delay:
      if (shape.plays != 1 || shape.delay != 0 || shape.phase != 0 ||
          event.waveform || event.phaseRad != 0 ||
          !positive(event.durationSeconds))
        return {};
      shape.delay = event.durationSeconds;
      cursor += shape.delay;
      break;
    case EventKind::ShiftPhase:
      if (shape.plays != 1 || shape.phase != 0 || event.waveform ||
          event.durationSeconds != 0 ||
          event.phaseRad != std::numbers::pi_v<double> / 2)
        return {};
      shape.phase = event.phaseRad;
      break;
    default:
      return {};
    }
    if (!std::isfinite(cursor))
      return {};
  }
  if (hasGaussian != (shape.plays != 0) ||
      ((shape.delay != 0 || shape.phase != 0) && shape.plays != 2))
    return {};
  const auto &sync = p.events[p.events.size() - 2], &read = p.events.back();
  if (sync.kind != EventKind::Synchronize ||
      sync.frames != std::vector<Id>{0, 1} || sync.waveform || sync.result ||
      !sameTime(sync.startSeconds, cursor) || sync.durationSeconds != 0 ||
      sync.phaseRad != 0 || sync.acquisition != AcquisitionKind::Other ||
      read.kind != EventKind::Acquire || read.frames != std::vector<Id>{1} ||
      read.waveform != s.id || read.result != 0 ||
      !sameTime(read.startSeconds, cursor) ||
      read.durationSeconds != s.durationSeconds || read.phaseRad != 0 ||
      read.acquisition != AcquisitionKind::IQ)
    return {};
  return shape;
}
// Translate the validated graph, collectively: readout excitation and SSA line
// synchronization are flattened to QIR's static frame/resource representation.
// No NVIDIA operation classes or attribute names are used by code generation.
struct LowerKernel final : OpConversionPattern<func::FuncOp> {
  const PulseProgram &p;
  LowerKernel(MLIRContext *ctx, const PulseProgram &p)
      : OpConversionPattern(ctx), p(p) {}
  LogicalResult matchAndRewrite(func::FuncOp f, OpAdaptor,
                                ConversionPatternRewriter &b) const override {
    auto loc = f.getLoc();
    auto i64 = b.getI64Type();
    auto f64 = b.getF64Type();
    auto ptr = LLVM::LLVMPointerType::get(b.getContext());
    auto v = LLVM::LLVMVoidType::get(b.getContext());
    auto t = [&](ArrayRef<Type> args, bool var = false) {
      return LLVM::LLVMFunctionType::get(v, args, var);
    };
    // Module was verified to have just this kernel; create all ABI
    // declarations.
    b.setInsertionPoint(f);
    b.create<LLVM::GlobalOp>(loc, LLVM::LLVMArrayType::get(b.getI8Type(), 3),
                             true, LLVM::Linkage::Private, "label",
                             b.getStringAttr(StringRef("r0\0", 3)));
    auto fn = b.create<LLVM::LLVMFuncOp>(
        loc, "main", LLVM::LLVMFunctionType::get(i64, {}, false));
    struct Decl {
      const char *name;
      LLVM::LLVMFunctionType type;
    };
    const Decl decls[] = {
        {"__quantum__rt__initialize", t({ptr})},
        {"__quantum__rt__result_record_output", t({ptr, ptr})},
        {"__quantum__qis__pulse__play__body", t({ptr, ptr})},
        {"__quantum__qis__pulse__delay__body", t({ptr, f64})},
        {"__quantum__qis__pulse__shift__phase__body", t({ptr, f64})},
        {"__quantum__qis__pulse__barrier__body", t({i64}, true)},
        {"__quantum__qis__pulse__acquire__body", t({ptr, f64, ptr})}};
    for (auto &d : decls)
      b.create<LLVM::LLVMFuncOp>(loc, d.name, d.type);
    auto *entry = fn.addEntryBlock(b);
    b.setInsertionPointToStart(entry);
    auto c64 = [&](int64_t n) -> Value {
      return b.create<LLVM::ConstantOp>(loc, i64, b.getI64IntegerAttr(n));
    };
    auto number = [&](double n) -> Value {
      return b.create<LLVM::ConstantOp>(loc, f64, b.getF64FloatAttr(n));
    };
    auto null = b.create<LLVM::ZeroOp>(loc, ptr).getResult();
    auto handle = b.create<LLVM::IntToPtrOp>(loc, ptr, c64(1)).getResult();
    auto call = [&](unsigned idx, ValueRange args) {
      b.create<LLVM::CallOp>(loc, decls[idx].type, decls[idx].name, args);
    };
    call(0, {null});
    // Event semantics rather than source operation spelling drive the calls.
    for (const auto &event : p.events) {
      switch (event.kind) {
      case EventKind::Play:
        call(2, {null, null});
        break;
      case EventKind::Delay:
        call(3, {null, number(event.durationSeconds)});
        break;
      case EventKind::ShiftPhase:
        call(4, {null, number(event.phaseRad)});
        break;
      case EventKind::Synchronize:
        call(5, {c64(2), null, handle});
        break;
      case EventKind::Acquire:
        call(6, {handle, number(event.durationSeconds), null});
        break;
      }
    }
    auto label = b.create<LLVM::AddressOfOp>(loc, ptr, "label").getResult();
    call(1, {null, label});
    b.create<LLVM::ReturnOp>(loc, ValueRange{c64(0)});
    b.eraseOp(f);
    return success();
  }
};
struct PulseConversion final : impl::PulseConversionPassBase<PulseConversion> {
  using Base::Base;
  explicit PulseConversion(PulseReadoutContract c) {
    frequencyHz = c.frequencyHz;
    squareAmplitude = c.squareAmplitude;
    durationSeconds = c.durationSeconds;
    classifiedBinaryReadout = c.classifiedBinaryReadout;
    identicalDriveAmplitudeConvention = c.identicalDriveAmplitudeConvention;
  }
  void runOnOperation() override {
    auto m = getOperation();
    auto &selector = getAnalysis<PulseAnalysisSelector>();
    PulseReadoutContract contract{frequencyHz, squareAmplitude, durationSeconds,
                                  classifiedBinaryReadout,
                                  identicalDriveAmplitudeConvention};
    const auto shape =
        selector.get() ? checkProfile(selector.get()->getProgram(), contract)
                       : std::nullopt;
    if (!shape) {
      m.emitError(
          "unsupported pulse graph or explicit readout contract mismatch");
      signalPassFailure();
      return;
    }
    auto p =
        selector.get()->getProgram(); // copy before the source IR is destroyed
    RewritePatternSet patterns(&getContext());
    patterns.add<LowerKernel>(&getContext(), p);
    LLVMConversionTarget target(getContext());
    target.addLegalOp<ModuleOp>();
    if (failed(applyFullConversion(m, target, std::move(patterns)))) {
      m.emitError("pulse to LLVM dialect conversion failed");
      signalPassFailure();
      return;
    }
    // Preserve QIR-specific metadata in a dialect-neutral dictionary until
    // LLVM export; no pulse source attributes survive conversion.
    SmallVector<StringAttr> old;
    for (auto attr : m->getAttrs())
      old.push_back(attr.getName());
    for (auto name : old)
      m->removeAttr(name);
    Builder b(&getContext());
    m->setAttr(
        "mqss.pulse_profile",
        b.getDictionaryAttr(
            {b.getNamedAttr("drive_hz",
                            b.getF64FloatAttr(p.frames[0].frequencyHz)),
             b.getNamedAttr("readout_hz",
                            b.getF64FloatAttr(p.frames[1].frequencyHz)),
             b.getNamedAttr("amplitude", b.getF64FloatAttr(shape->amplitude)),
             b.getNamedAttr("sigma_s", b.getF64FloatAttr(shape->sigma)),
             b.getNamedAttr("duration_s", b.getF64FloatAttr(shape->duration)),
             b.getNamedAttr("acquire_s",
                            b.getF64FloatAttr(p.events.back().durationSeconds)),
             b.getNamedAttr("plays", b.getI64IntegerAttr(shape->plays)),
             b.getNamedAttr("delay_s", b.getF64FloatAttr(shape->delay)),
             b.getNamedAttr("phase_rad", b.getF64FloatAttr(shape->phase))}));
    if (failed(verify(m)))
      signalPassFailure();
  }
};
} // namespace
std::unique_ptr<Pass> PulseConversionPass() {
  return std::make_unique<PulseConversion>();
}
std::unique_ptr<Pass> PulseConversionPass(PulseReadoutContract c) {
  return std::make_unique<PulseConversion>(c);
}
} // namespace mqss::mqssci::codegen
