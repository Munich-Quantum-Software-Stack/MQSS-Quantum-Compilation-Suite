// Author: Jorge Echavarria
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "Passes/CodeGen/PulseCodeGen.h"
#include "mlir/IR/BuiltinOps.h"
#include "mlir/IR/Verifier.h"
#include "mlir/Target/LLVMIR/ModuleTranslation.h"

#include "llvm/IR/Constants.h"
#include "llvm/IR/Instructions.h"
#include "llvm/IR/Metadata.h"
#include "llvm/IR/Module.h"
#include "llvm/IR/Verifier.h"
#include "llvm/Support/raw_ostream.h"

#include <cmath>
#include <limits>
#include <numbers>
#include <vector>
using namespace mlir;
namespace mqss::mqssci::codegen {
namespace {
// Export actual LLVM dialect operations; add the draft profile metadata and
// verify LLVM IR.
struct PulseLLVMIRExport final
    : PassWrapper<PulseLLVMIRExport, OperationPass<ModuleOp>> {
  MLIR_DEFINE_EXPLICIT_INTERNAL_INLINE_TYPE_ID(PulseLLVMIRExport)
  explicit PulseLLVMIRExport(llvm::raw_ostream &out) : out(&out) {}
  PulseLLVMIRExport(const PulseLLVMIRExport &p) : PassWrapper(p), out(p.out) {}
  StringRef getArgument() const override { return "pulse-llvm-ir-export"; }
  void runOnOperation() override {
    auto m = getOperation();
    auto fail = [&](StringRef s) {
      m.emitError(s);
      signalPassFailure();
    };
    auto profile = m->getAttrOfType<DictionaryAttr>("mqss.pulse_profile");
    if (!profile || profile.size() != 9 || m->getAttrs().size() != 1)
      return fail("missing or invalid pulse profile metadata");
    auto value = [&](StringRef key) -> double {
      auto a = profile.getAs<FloatAttr>(key);
      return a && a.getType().isF64()
                 ? a.getValueAsDouble()
                 : std::numeric_limits<double>::quiet_NaN();
    };
    double fd = value("drive_hz"), fr = value("readout_hz"),
           a = value("amplitude"), s = value("sigma_s"),
           t = value("duration_s"), r = value("acquire_s"),
           delay = value("delay_s"), phase = value("phase_rad");
    auto playCount = profile.getAs<IntegerAttr>("plays");
    if (!playCount || !playCount.getType().isInteger(64) ||
        playCount.getInt() < 0 || playCount.getInt() > 2)
      return fail("invalid static play count");
    auto plays = static_cast<unsigned>(playCount.getInt());
    for (double x : {fd, fr, a, s, t, r, delay, phase})
      if (!std::isfinite(x))
        return fail("invalid pulse profile scalar");
    if (fd <= 0 || fr <= 0 || r <= 0 || delay < 0 ||
        (phase != 0 && phase != std::numbers::pi_v<double> / 2) ||
        ((delay != 0 || phase != 0) && plays != 2) ||
        (plays == 0 ? (a != 0 || s != 0 || t != 0)
                    : (a <= 0 || a > 1 || s <= 0 || t <= 0 || s > t)))
      return fail("invalid restricted pulse profile");
    // Generic MLIR -> LLVM translation, not a string template.
    OwningOpRef<ModuleOp> copy(cast<ModuleOp>(m->clone()));
    (*copy)->removeAttr("mqss.pulse_profile");
    if (failed(verify(*copy)))
      return fail("invalid LLVM dialect module");
    llvm::LLVMContext ctx;
    auto ir = translateModuleToLLVMIR(*copy, ctx);
    if (!ir)
      return fail("LLVM IR export failed");
    // Only the generic MLIR translator's debug-version flag is expected.
    // The draft-profile flags below are the authoritative set.
    if (auto *flags = ir->getNamedMetadata("llvm.module.flags")) {
      if (flags->getNumOperands() != 1)
        return fail("unexpected LLVM module flags");
      auto *node = flags->getOperand(0);
      auto *key = node->getNumOperands() == 3
                      ? llvm::dyn_cast<llvm::MDString>(node->getOperand(1))
                      : nullptr;
      if (!key || key->getString() != "Debug Info Version")
        return fail("unexpected LLVM module flag");
      ir->eraseNamedMetadata(flags);
    }
    auto *main = ir->getFunction("main");
    auto *acquire = ir->getFunction("__quantum__qis__pulse__acquire__body");
    if (!main || !acquire || acquire->arg_size() != 3 || ir->size() != 8 ||
        ir->global_size() != 1)
      return fail("missing QIR entry point or acquire ABI");
    // Verify that the lowered graph contains the exact required sequence.
    // In particular, do not treat arbitrary LLVM as pulse IR merely because
    // someone attached the dictionary.
    if (main->size() != 1 || main->arg_size() != 0 ||
        !main->getReturnType()->isIntegerTy(64))
      return fail("unsupported QIR entry point");
    // Ordered ABI call indices mirror the conversion's declarations.
    const char *names[] = {"__quantum__rt__initialize",
                           "__quantum__rt__result_record_output",
                           "__quantum__qis__pulse__play__body",
                           "__quantum__qis__pulse__delay__body",
                           "__quantum__qis__pulse__shift__phase__body",
                           "__quantum__qis__pulse__barrier__body",
                           "__quantum__qis__pulse__acquire__body"};
    std::vector<unsigned> expected{0};
    for (unsigned i = 0; i < plays; ++i) {
      if (i && delay != 0)
        expected.push_back(3);
      if (i && phase != 0)
        expected.push_back(4);
      expected.push_back(2);
    }
    expected.insert(expected.end(), {5, 6, 1});
    auto *label = ir->getGlobalVariable("label", true);
    auto *init =
        label && label->hasInitializer()
            ? llvm::dyn_cast<llvm::ConstantDataArray>(label->getInitializer())
            : nullptr;
    if (!label || !label->isConstant() || !label->hasPrivateLinkage() ||
        !init || !init->isString() ||
        init->getAsString() != StringRef("r0\0", 3))
      return fail("incorrect QIR result label");
    for (auto &fn : *ir)
      if (&fn != main && !fn.isDeclaration())
        return fail("unexpected function definition");
    auto isNull = [](llvm::Value *v) {
      return llvm::isa<llvm::ConstantPointerNull>(v);
    };
    auto intIs = [](llvm::Value *v, uint64_t n) {
      auto *c = llvm::dyn_cast<llvm::ConstantInt>(v);
      return c && c->equalsInt(n);
    };
    auto isHandle = [&](llvm::Value *v) {
      auto *c = llvm::dyn_cast<llvm::ConstantExpr>(v);
      return c && c->getOpcode() == llvm::Instruction::IntToPtr &&
             intIs(c->getOperand(0), 1);
    };
    auto fpIs = [](llvm::Value *v, double x) {
      auto *c = llvm::dyn_cast<llvm::ConstantFP>(v);
      return c && c->getValueAPF().convertToDouble() == x;
    };
    unsigned pos = 0;
    for (auto &inst : main->front()) {
      if (auto *call = llvm::dyn_cast<llvm::CallInst>(&inst)) {
        if (pos >= expected.size() || !call->getCalledFunction() ||
            call->getCalledFunction()->getName() != names[expected[pos]])
          return fail("incorrect QIR call sequence");
        const auto op = expected[pos++];
        const unsigned arities[] = {1, 2, 2, 2, 2, 3, 3};
        if (call->arg_size() != arities[op])
          return fail("incorrect QIR call arity");
        if ((op == 0 && !isNull(call->getArgOperand(0))) ||
            (op == 1 && (!isNull(call->getArgOperand(0)) ||
                         call->getArgOperand(1) != label)) ||
            (op == 2 && (!isNull(call->getArgOperand(0)) ||
                         !isNull(call->getArgOperand(1)))) ||
            (op == 3 && (!isNull(call->getArgOperand(0)) ||
                         !fpIs(call->getArgOperand(1), delay))) ||
            (op == 4 && (!isNull(call->getArgOperand(0)) ||
                         !fpIs(call->getArgOperand(1), phase))) ||
            (op == 5 && (!intIs(call->getArgOperand(0), 2) ||
                         !isNull(call->getArgOperand(1)) ||
                         !isHandle(call->getArgOperand(2)))) ||
            (op == 6 && (!isHandle(call->getArgOperand(0)) ||
                         !fpIs(call->getArgOperand(1), r) ||
                         !isNull(call->getArgOperand(2)))))
          return fail("incorrect QIR call argument or metadata mismatch");
      } else if (auto *ret = llvm::dyn_cast<llvm::ReturnInst>(&inst)) {
        if (pos != expected.size() || !intIs(ret->getReturnValue(), 0))
          return fail("incorrect QIR return");
      } else
        return fail("unexpected lowered instruction");
    }
    if (pos != expected.size())
      return fail("incomplete QIR call sequence");
    main->getEntryBlock().setName("entry");
    main->addFnAttr("entry_point");
    main->addFnAttr("qir_profiles", "pulse_profile");
    main->addFnAttr("output_labeling_schema", "schema_id");
    main->addFnAttr("required_num_results", "1");
    acquire->addFnAttr("irreversible");
    acquire->addParamAttr(2, llvm::Attribute::WriteOnly);
    auto i32 = [&](uint32_t x) {
      return llvm::ConstantInt::get(llvm::Type::getInt32Ty(ctx), x);
    };
    auto i1 = [&](bool x) {
      return llvm::ConstantInt::get(llvm::Type::getInt1Ty(ctx), x);
    };
    ir->addModuleFlag(llvm::Module::Error, "qir_major_version", i32(2));
    ir->addModuleFlag(llvm::Module::Max, "qir_minor_version", i32(0));
    for (auto name : {"dynamic_port_management", "dynamic_frame_management",
                      "dynamic_waveform_management"})
      ir->addModuleFlag(llvm::Module::Error, name, i1(false));
    auto mdInt = [&](uint64_t x) -> llvm::Metadata * {
      return llvm::ConstantAsMetadata::get(
          llvm::ConstantInt::get(llvm::Type::getInt64Ty(ctx), x));
    };
    auto mdF = [&](double x) -> llvm::Metadata * {
      return llvm::ConstantAsMetadata::get(
          llvm::ConstantFP::get(llvm::Type::getDoubleTy(ctx), x));
    };
    auto mdS = [&](StringRef x) -> llvm::Metadata * {
      return llvm::MDString::get(ctx, x);
    };
    auto add = [&](StringRef key,
                   std::initializer_list<llvm::Metadata *> fields) {
      ir->getOrInsertNamedMetadata(key)->addOperand(
          llvm::MDNode::get(ctx, fields));
    };
    add("qir.pulse.ports", {mdInt(0), mdS("drive_q0")});
    add("qir.pulse.ports", {mdInt(1), mdS("readout_q0")});
    add("qir.pulse.frames", {mdInt(0), mdInt(0), mdF(fd), mdF(0.)});
    add("qir.pulse.frames", {mdInt(1), mdInt(1), mdF(fr), mdF(0.)});
    // A readout-only job has no drive waveform. Preserve the empty table.
    ir->getOrInsertNamedMetadata("qir.pulse.waveforms");
    if (plays)
      add("qir.pulse.waveforms",
          {mdInt(0), mdS("gaussian"), mdF(a), mdF(s), mdF(t)});
    if (llvm::verifyModule(*ir, &llvm::errs()))
      return fail("invalid generated LLVM IR");
    ir->print(*out, nullptr);
  }
  llvm::raw_ostream *out;
};
} // namespace
std::unique_ptr<Pass> PulseLLVMIRExportPass(llvm::raw_ostream &out) {
  return std::make_unique<PulseLLVMIRExport>(out);
}
} // namespace mqss::mqssci::codegen
