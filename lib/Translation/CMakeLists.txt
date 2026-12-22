add_mlir_library(
  MQSSCITranslation
  QASM2ToQuake.cpp
  MLIRToTarget.cpp
  TranslateToIQMJSON.cpp
  LINK_LIBS
  PUBLIC
  MQSSSupportedDialects
  MQSSCICodeGenPasses
  MQSSCITransformPasses
  MQSSCIPipelines
  MLIRIR
  MLIRFuncDialect
  MLIRPass
  MLIRTranslateLib)

target_include_directories(
  MQSSCITranslation PUBLIC $<BUILD_INTERFACE:${MQSSCI_ROOT_DIR}/include>
                           $<BUILD_INTERFACE:${MQSSCI_ROOT_DIR_BINARY}/include>)

if(MQSS_ENABLE_PULSE)
  target_link_libraries(MQSSCITranslation PUBLIC MQSSPulseLowering)
  if(TARGET obj.MQSSCITranslation)
    target_compile_definitions(obj.MQSSCITranslation
                               PRIVATE MQSS_ENABLE_PULSE=1)
  endif()
endif()
