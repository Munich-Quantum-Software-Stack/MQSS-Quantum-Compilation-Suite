# Author: Jorge Echavarria Build against the one MLIR instance selected by MQSS;
# never link a wheel's LLVM.
set(MQSS_CUDAQ_PULSE_SOURCE_DIR
    ""
    CACHE PATH "CUDA-Q Pulse v0.1.0 source")
if(NOT
   EXISTS
   "${MQSS_CUDAQ_PULSE_SOURCE_DIR}/core/mlir/include/cudaq-pulse/Dialect/Pulse/PulseOps.td"
)
  message(
    FATAL_ERROR
      "Set MQSS_CUDAQ_PULSE_SOURCE_DIR to NVIDIA cudaq-pulse v0.1.0 checkout")
endif()
set(_pulse_inc "${MQSS_CUDAQ_PULSE_SOURCE_DIR}/core/mlir/include")
set(_pulse_gen "${CMAKE_CURRENT_BINARY_DIR}/cudaq-pulse-generated")
include_directories("${_pulse_inc}" "${_pulse_gen}")
add_subdirectory("${_pulse_inc}/cudaq-pulse/Dialect/Pulse"
                 "${_pulse_gen}/cudaq-pulse/Dialect/Pulse")
add_subdirectory("${MQSS_CUDAQ_PULSE_SOURCE_DIR}/core/mlir/dialects/Pulse"
                 "${CMAKE_CURRENT_BINARY_DIR}/cudaq-pulse-dialect")
# Pulse components build against the same MLIR and use the MQSS pass layout.
set(_pulse_mqss "${CMAKE_CURRENT_LIST_DIR}/..")
set(_pulse_pass_gen "${CMAKE_CURRENT_BINARY_DIR}/mqss-pulse-generated")
add_subdirectory("${_pulse_mqss}/include/Passes/Pulse"
                 "${_pulse_pass_gen}/Passes/Pulse")
include_directories("${_pulse_pass_gen}")
add_library(MQSSPulseDialectRegistration STATIC
            "${_pulse_mqss}/lib/Dialects/Pulse/CudaqPulseDialect.cpp")
add_dependencies(MQSSPulseDialectRegistration CudaqPulsePulseIncGen)
target_include_directories(MQSSPulseDialectRegistration
                           PUBLIC "${_pulse_mqss}/include")
target_link_libraries(MQSSPulseDialectRegistration PUBLIC CudaqPulsePulse
                                                          MLIRIR)
set_target_properties(MQSSPulseDialectRegistration
                      PROPERTIES POSITION_INDEPENDENT_CODE ON)
add_library(
  MQSSPulseLowering STATIC
  "${_pulse_mqss}/lib/Passes/Analysis/Pulse/PulseAnalysis.cpp"
  "${_pulse_mqss}/lib/Passes/Analysis/Pulse/CudaqPulseExtractor.cpp"
  "${_pulse_mqss}/lib/Passes/Transforms/Pulse/PulseFrequencyCorrectionPass.cpp"
  "${_pulse_mqss}/lib/Passes/CodeGen/Pulse/PulseConversionPass.cpp"
  "${_pulse_mqss}/lib/Passes/CodeGen/Pulse/PulseLLVMIRExportPass.cpp"
  "${_pulse_mqss}/lib/Passes/Pipelines/Pulse/PulsePipeline.cpp"
  "${_pulse_mqss}/lib/Translation/Pulse/PulseTranslation.cpp"
  "${_pulse_mqss}/lib/Passes/Pipelines/Pulse/PulseSource.cpp")
add_dependencies(MQSSPulseLowering CudaqPulsePulseIncGen MQSSPulsePassIncGen)
target_include_directories(MQSSPulseLowering PUBLIC "${_pulse_mqss}/include"
                                                    "${_pulse_pass_gen}")
target_link_libraries(
  MQSSPulseLowering
  PUBLIC MQSSPulseDialectRegistration
         MLIRFuncDialect
         MLIRArithDialect
         MLIRPass
         MLIRParser
         MLIRLLVMDialect
         MLIRLLVMCommonConversion
         MLIRTransforms
         MLIRBuiltinToLLVMIRTranslation
         MLIRLLVMToLLVMIRTranslation
         MLIRTargetLLVMIRExport
         LLVMCore
         LLVMSupport
         MLIRTranslateLib)
target_compile_definitions(MQSSPulseLowering PUBLIC MQSS_ENABLE_PULSE=1)
set_target_properties(MQSSPulseLowering PROPERTIES POSITION_INDEPENDENT_CODE ON)
