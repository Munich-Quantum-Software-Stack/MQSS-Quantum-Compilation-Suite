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

#include "Extractor.h"
#include "Utils/DialectUtils.h"

#include <llvm/Support/raw_ostream.h>
#include <mlir/Dialect/Utils/StaticValueUtils.h>

class QuakeAnalysis : public MyModuleAnalysis {

public:
  QuakeAnalysis(ModuleOp module) : module(module) {
    gatherOpInfo();
    if (!llvm::any_of(KernelDialectInfo, [](const auto &entry) {
          return entry.first->hasAttr(cudaq::entryPointAttrName);
        })) {
      mlir::emitError(module.getLoc(),
                      "QuakeExtractor: module does not contain an entrypoint "
                      "(no func with \"cudaq-entrypoint\")");
      _valid = false;
    }
  }

  SmallVector<func::FuncOp, 16> fetchQuantumKernels() override {
    SmallVector<func::FuncOp, 16> kernels;
    for (auto funcOp : module.getOps<func::FuncOp>()) {
      if (funcOp.isExternal()) // skip declarations with no body
        continue;
      if (funcOp->hasAttr(cudaq::entryPointAttrName) ||
          llvm::any_of(funcOp.getArguments(), [](BlockArgument arg) {
            return isa<quake::RefType, quake::VeqType>(arg.getType());
          }))
        kernels.push_back(funcOp);
    }
    return kernels;
  }

  // Gather Information (QuantumView) about every operation
  void gatherOpInfo() override {

    auto QuantumKernels = fetchQuantumKernels();

    for (auto kernel : QuantumKernels) {
      QuantumKernelInfo kernelInfo;
      kernel.getBody().walk([&](Operation *Op) {
        if (Op->getDialect()->getNamespace() == "quake") {

          if (auto allocaOp = dyn_cast<quake::AllocaOp>(Op)) {
            kernelInfo.AllocatedQubits += getAllocatedQubits(allocaOp);
            if (kernelInfo.AllocOp) {
              mlir::emitError(allocaOp->getLoc(),
                              "QuakeExtractor: gaterOpInfo: Can Only have 1 "
                              "allocaOp in a kernel");
              _valid = false;
              return;
            }
            kernelInfo.AllocOp = allocaOp;
            return;
          }
          auto view = createQuantumView(Op, kernelInfo.NumMeasureQubits);
          kernelInfo.OpQViewMap[Op] = view;
        }
      });
      KernelDialectInfo[kernel] = std::move(kernelInfo);
    }
  }

  mlir::LogicalResult verifyModule() override { return module.verify(); }

  bool addOperation(Operation *NewOp) override {
    if (NewOp->getDialect()->getNamespace() != "quake") {
      return true;
    }
    auto funcOp = NewOp->getParentOfType<mlir::func::FuncOp>();
    if (!funcOp) {
      mlir::emitError(
          NewOp->getLoc(),
          "QuakeExtractor: Adding New Op: Parent Function not found!");
      return false;
    }
    if (!KernelDialectInfo.count(funcOp)) {
      mlir::emitError(
          NewOp->getLoc(),
          "QuakeExtractor: Adding New Op: No QuantumOpInfo for funcOp");
      return false;
    }
    auto &QInfo = KernelDialectInfo[funcOp].OpQViewMap;
    if (QInfo.count(NewOp)) {
      mlir::emitError(NewOp->getLoc(), "QuakeExtractor: Adding New Op: Op "
                                       "already present in QuantumInfoMap");
      return false;
    }
    auto view =
        createQuantumView(NewOp, KernelDialectInfo[funcOp].NumMeasureQubits);
    QInfo[NewOp] = view;
    return true;
  }

  bool removeOperation(Operation *Op) override {
    if (Op->getDialect()->getNamespace() != "quake") {
      return true;
    }
    auto funcOp = Op->getParentOfType<mlir::func::FuncOp>();
    if (!funcOp) {
      mlir::emitError(
          Op->getLoc(),
          "QuakeExtractor: Removing Op: Parent Function not found!");
      return false;
    }
    if (!KernelDialectInfo.count(funcOp)) {
      mlir::emitError(
          Op->getLoc(),
          "QuakeExtractor: Removing Op: No QuantumOpInfo for funcOp");
      return false;
    }
    auto &QInfo = KernelDialectInfo[funcOp].OpQViewMap;
    if (!QInfo.count(Op)) {
      mlir::emitError(Op->getLoc(), "QuakeExtractor: Removing Op: Op "
                                    "Not present in QuantumInfoMap");
      return false;
    }
    QInfo.erase(Op);
    return true;
  }

  bool refreshOperation(Operation *Op) override {
    if (Op->getDialect()->getNamespace() != "quake")
      return true;
    auto funcOp = Op->getParentOfType<mlir::func::FuncOp>();
    if (!funcOp)
      return true;
    auto kernelIt = KernelDialectInfo.find(funcOp);
    if (kernelIt == KernelDialectInfo.end())
      return true; // not a tracked kernel
    auto &QInfo = kernelIt->second.OpQViewMap;
    auto viewIt = QInfo.find(Op);
    if (viewIt == QInfo.end())
      return true; // op is not tracked (e.g. alloca)
    // Rebuilding a measurement view would bump NumMeasureQubits and hand out
    // fresh classical bit indices a second time, so keep the existing one.
    if (viewIt->second.isMeasureOp)
      return true;
    viewIt->second = createQuantumView(Op, kernelIt->second.NumMeasureQubits);
    return true;
  }

  bool clearKernelBody(func::FuncOp &kernel,
                       std::set<Operation *> notToErase) override {
    // cleaning the mlir::funcOp corresponding to the quake circuit
    if (!KernelDialectInfo.count(kernel)) {
      mlir::emitError(kernel->getLoc(),
                      "QuakeExtractor: No QuantumOpInfo for funcOp");
      return false;
    }
    auto &QInfo = KernelDialectInfo[kernel].OpQViewMap;
    for (auto &[Op, qview] : QInfo) {
      if (notToErase.count(Op))
        continue;
      QInfo.erase(Op);
      Op->erase();
    }
    return true;
  }

  bool UpdateOperands(Operation *Op, QubitRole Role, mlir::Value OrigValue,
                      mlir::Value NewValue) {
    auto funcOp = getOpParentFunc(Op);
    if (!KernelDialectInfo.count(funcOp)) {
      mlir::emitError(Op->getLoc(),
                      "QuakeExtractor: No QuantumOpInfo for funcOp");
      return false;
    }
    auto &QInfo = KernelDialectInfo[funcOp].OpQViewMap;
    if (!QInfo.count(Op)) {
      mlir::emitError(Op->getLoc(),
                      "QuakeExtractor: Op not present in QuantumInfoMap");
      return false;
    }
    QuantumOpView OpQView = QInfo[Op];
    auto &Operands = OpQView.getQubits(Role).in;
    auto it = std::find(Operands.begin(), Operands.end(), OrigValue);
    if (it == Operands.end()) {
      return false; // originalValue not found
    }
    *it = NewValue;
    return true;
  }

  MapVector<func::FuncOp, QuantumKernelInfo> &getKernelDialectInfo() override {
    return KernelDialectInfo;
  }

  const std::optional<QuantumOpView> getOpInfo(Operation *Op) override {
    auto funcOp = Op->getParentOfType<mlir::func::FuncOp>();
    if (!KernelDialectInfo.count(funcOp)) {
      mlir::emitError(
          Op->getLoc(),
          "QuakeExtractor: Get Op Info: No QuantumOpInfo for funcOp");
      return std::nullopt;
    }

    auto QInfo = KernelDialectInfo[funcOp].OpQViewMap;
    if (!QInfo.count(Op)) {
      mlir::emitError(
          Op->getLoc(),
          "QuakeExtractor: Get Op Info: Op not present QuantumInfoMap");
      return std::nullopt;
    }
    return QInfo[Op];
  }

  [[nodiscard]] bool isValid() const override { return _valid; }

private:
  ModuleOp module;
  MapVector<func::FuncOp, QuantumKernelInfo> KernelDialectInfo;
  int nextClassicalBit = 0;
  bool _valid = true;

  std::tuple<QubitID, mlir::Value> extractQubits(const mlir::Value &Operand) {
    QubitID ID;
    if (!Operand) {
      return {ID, Operand};
    }
    if (auto ext_ref = Operand.getDefiningOp<quake::ExtractRefOp>()) {
      ID.base = ext_ref.getVeq();

      if (ext_ref.hasConstantIndex()) {
        ID.index = mlir::getAsIndexOpFoldResult(
            ext_ref->getContext(),
            ext_ref.getConstantIndex()); // std::size_t -> IntegerAttr ->
                                         // OpFoldResult
      } else {
        ID.index = ext_ref.getIndex(); // already a Value -> OpFoldResult
      }
    } else if (auto alloc = Operand.getDefiningOp<quake::AllocaOp>();
               alloc && isa<quake::RefType>(alloc.getType())) {
      // Quake: a bare `quake.alloca !quake.ref` is the kernel's only
      // allocation
      // (QuakeExtractor allows just one alloca per kernel), so it is qubit 0.
      ID.base = Operand;
      ID.index = mlir::getAsIndexOpFoldResult(Operand.getContext(), 0);
    } else {
      ID.base = Operand;
    }
    return {ID, Operand};
  }

  const QuantumOpView createQuantumView(Operation *Op,
                                        size_t &NumMeasureQubits) {

    QuantumOpView view;
    if (!mlir::isMemoryEffectFree(Op)) {
      view.hasSideEffects = true;
    }

    if (auto gate = dyn_cast<quake::OperatorInterface>(Op)) {
      // Gather the Control Qubits
      view.isAdjoint = gate.isAdj();

      for (auto ctrl : gate.getControls()) {
        auto [ID, Operand] = extractQubits(ctrl);
        view.getQubits(QubitRole::Control).ids.push_back(ID);
        view.getQubits(QubitRole::Control).in.push_back(Operand);
      }
      // Gather the Target Qubits
      for (auto t : gate.getTargets()) {
        auto [ID, Operand] = extractQubits(t);
        view.getQubits(QubitRole::Target).ids.push_back(ID);
        view.getQubits(QubitRole::Target).in.push_back(Operand);
      }
      // Gather Parameters if any (E.g. Rotation Angle)
      for (auto p : gate.getParameters()) {
        view.params.push_back(p);
      }
      auto [isQGateOp, GateTy] = isQuakeQuantumGate(Op);
      if (isQGateOp) {
        view.GateTy = parseGateTy(GateTy);
      }
    } else if (auto extract_refop = dyn_cast<quake::ExtractRefOp>(Op)) {
      // Do something
      QubitID ID;
      ID.base = extract_refop.getVeq();
      if (extract_refop.hasConstantIndex()) {
        ID.index = mlir::getAsIndexOpFoldResult(
            extract_refop->getContext(), extract_refop.getConstantIndex());
      } else {
        ID.index = extract_refop.getIndex(); // already a Value -> OpFoldResult
      }
      view.getQubits(QubitRole::Target).ids.push_back(ID);
    } else if (auto quakemeasop = dyn_cast<quake::MeasurementInterface>(Op)) {
      NumMeasureQubits +=
          getMeasurementResultCount(quakemeasop, view.measurements);
      view.isMeasureOp = true;

      for (unsigned i = 0; i < quakemeasop->getNumOperands(); i++) {
        QubitID ID;
        auto resop = quakemeasop->getResults()[i];

        auto gop = quakemeasop->getOperand(i);

        ID.base = gop;
        ID.index = nullptr;
        view.getQubits(QubitRole::Target).ids.push_back(ID);
        view.getQubits(QubitRole::Target).in.push_back(gop);
        view.getQubits(QubitRole::Target).out.push_back(resop);
      }
    }
    return view;
  }

  mlir::func::FuncOp getOpParentFunc(Operation *Op) {
    auto funcOp = Op->getParentOfType<mlir::func::FuncOp>();
    return funcOp;
  }

  int64_t
  getMeasurementResultCount(quake::MeasurementInterface meas,
                            SmallVector<MeasurementInfo> &measurements) {
    // Usually the measured qubit/register is operand 0.
    if (meas->getNumOperands() == 0)
      return 0;

    auto operand = meas->getOperand(0);
    if (!operand.getDefiningOp()) {
      mlir::emitError(operand.getLoc(),
                      "QuakeExtractor: No defining Op for Measurement Operand");
      return 0;
    }

    if (auto RefOp = dyn_cast<quake::ExtractRefOp>(operand.getDefiningOp())) {
      auto q = static_cast<int64_t>(RefOp.getConstantIndex());
      auto qofr = mlir::getAsIndexOpFoldResult(RefOp.getContext(), q);
      measurements.push_back({qofr, nextClassicalBit++});
      return 1;
    }
    // Bare `quake.alloca !quake.ref`: the kernel's only allocation, so qubit 0.
    if (mlir::isa<quake::RefType>(operand.getType()) &&
        isa<quake::AllocaOp>(operand.getDefiningOp())) {
      auto qofr = mlir::getAsIndexOpFoldResult(operand.getContext(), 0);
      measurements.push_back({qofr, nextClassicalBit++});
      return 1;
    }

    mlir::Type measuredTy = operand.getType();
    if (auto veqTy = dyn_cast<quake::VeqType>(measuredTy)) {
      if (veqTy.hasSpecifiedSize()) {
        for (auto q = 0; q < veqTy.getSize(); ++q) {
          auto qofr = mlir::getAsIndexOpFoldResult(veqTy.getContext(), q);
          measurements.push_back({qofr, nextClassicalBit++});
        }
        return static_cast<int64_t>(veqTy.getSize());
      }

      return -1; // dynamic-size register
    }

    return -1;
  }

  int64_t getAllocatedQubits(quake::AllocaOp alloc) {
    mlir::Type ty = alloc.getResult().getType();
    if (mlir::isa<quake::RefType>(ty))
      return 1;
    if (auto veqTy = mlir::dyn_cast<quake::VeqType>(ty))
      if (veqTy.hasSpecifiedSize())
        return static_cast<int64_t>(veqTy.getSize());
    return 0;
  }
};
