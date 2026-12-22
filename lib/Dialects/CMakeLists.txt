add_mlir_dialect_library(
  MQSSSupportedDialects
  Dialects.cpp
  LINK_LIBS
  PUBLIC
  CUDAQ::CC
  CUDAQ::Quake
  CUDAQ::QEC
  CATALYST::MBQC
  CATALYST::QRef
  CATALYST::Quantum
  MLIRFuncDialect # <--- Fixes the func.func error
  MLIRArithDialect # <--- For constants and math
  MLIRControlFlowDialect # <--- For branching/returns
  MLIRLLVMDialect
  MLIRLinalgDialect
  MLIRIR
  MLIRLLVMCommonConversion
  MLIRBuiltinToLLVMIRTranslation
  MLIRLLVMToLLVMIRTranslation
  MLIRFuncInlinerExtension
  MLIRLLVMIRTransforms
  # Conversions
  MLIRArithToLLVM
  MLIRComplexToLibm
  MLIRComplexToLLVM
  MLIRControlFlowToLLVM
  MLIRFuncToLLVM
  MLIRMathToFuncs
  MLIRMathToLLVM
  # Translation
  MLIRTargetLLVMIRExport)

if(MQSS_ENABLE_PULSE)
  target_link_libraries(MQSSSupportedDialects
                        PUBLIC MQSSPulseDialectRegistration)
  target_compile_definitions(MQSSSupportedDialects PUBLIC MQSS_ENABLE_PULSE=1)
  if(TARGET obj.MQSSSupportedDialects)
    target_compile_definitions(obj.MQSSSupportedDialects
                               PRIVATE MQSS_ENABLE_PULSE=1)
    target_include_directories(obj.MQSSSupportedDialects
                               PRIVATE "${MQSSCI_ROOT_DIR}/include")
  endif()
endif()
