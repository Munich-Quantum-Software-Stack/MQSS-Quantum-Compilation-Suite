// Author: Jorge Echavarria
#include "Passes/CodeGen/PulseCodeGen.h"
#include "Passes/Transforms/PulseTransforms.h"
#include "mlir/IR/DialectRegistry.h"
#include "mlir/Tools/mlir-opt/MlirOptMain.h"
int main(int argc, char **argv) {
  mlir::DialectRegistry r;
  mqss::mqssci::registerPulseDialects(r);
  mqss::mqssci::opt::registerMQSSPulseTransformsPasses();
  mqss::mqssci::codegen::registerMQSSPulseCodeGenPasses();
  return mlir::asMainReturnCode(
      mlir::MlirOptMain(argc, argv, "MQSS Pulse component driver", r));
}
