add_mlir_library(
  MQSSCIInterfaces
  MQSSCompiler.cpp
  PulseCompilation.cpp
  LINK_LIBS
  PUBLIC
  MQSSCITransformPasses
  MQSSCIVerificationPasses
  MQSSCIPipelines
  MQSSCITranslation
  MQSSCICodeGenPasses)

target_compile_options(MQSSCIInterfaces PRIVATE -fexceptions)
if(TARGET obj.MQSSCIInterfaces)
  target_compile_options(obj.MQSSCIInterfaces PRIVATE -fexceptions)
  if(CMAKE_BUILD_TYPE STREQUAL "Debug")
    target_compile_definitions(obj.MQSSCIInterfaces PRIVATE MQSS_ENABLE_DEBUG)
  endif()
endif()

if(MQSS_ENABLE_PULSE)
  target_link_libraries(MQSSCIInterfaces PUBLIC MQSSPulseLowering)
  target_compile_definitions(MQSSCIInterfaces PUBLIC MQSS_ENABLE_PULSE=1)
  # With the shared-library configuration used by QRM&CI, downstream --as-needed
  # can discard MQSS dialect DSOs before later static LLVM archives are
  # processed. That duplicates LLVM option registration at startup. Keep the
  # existing shared dependency set on GNU-style linkers, matching QRM&CI's own
  # guarded linker policy.
  include(CheckLinkerFlag)
  check_linker_flag(CXX "LINKER:--no-as-needed" MQSS_PULSE_NO_AS_NEEDED)
  if(MQSS_PULSE_NO_AS_NEEDED)
    target_link_options(MQSSCIInterfaces INTERFACE "LINKER:--no-as-needed")
  endif()
  if(TARGET obj.MQSSCIInterfaces)
    target_compile_definitions(obj.MQSSCIInterfaces PRIVATE MQSS_ENABLE_PULSE=1)
  endif()
endif()
