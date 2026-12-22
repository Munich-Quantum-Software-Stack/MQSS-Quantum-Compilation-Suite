# Author: Jorge Echavarria
set(LLVM_TARGET_DEFINITIONS PulseTransforms.td)
mlir_tablegen(PulseTransforms.h.inc -gen-pass-decls -name MQSSPulseTransforms)
set(LLVM_TARGET_DEFINITIONS PulseCodeGen.td)
mlir_tablegen(PulseCodeGen.h.inc -gen-pass-decls -name MQSSPulseCodeGen)
add_public_tablegen_target(MQSSPulsePassIncGen)
