# Author: Jorge Echavarria
cmake_minimum_required(VERSION 3.20)
project(MQSSNativePulseTest LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
find_package(MLIR REQUIRED CONFIG)
list(APPEND CMAKE_MODULE_PATH "${MLIR_CMAKE_DIR}" "${LLVM_CMAKE_DIR}")
include(TableGen)
include(AddLLVM)
include(AddMLIR)
include_directories(SYSTEM ${LLVM_INCLUDE_DIRS} ${MLIR_INCLUDE_DIRS})
add_definitions(${LLVM_DEFINITIONS})
include(../cmake/MQSSPulseDialect.cmake)
add_executable(native-pulse-test main.cpp)
target_link_libraries(native-pulse-test PRIVATE MQSSPulseLowering)
set(QRMCI_SOURCE_DIR
    ""
    CACHE PATH "QRM-and-CI repository with pulse patch")
if(QRMCI_SOURCE_DIR)
  target_sources(
    native-pulse-test PRIVATE ../lib/MQSSCIInterfaces/PulseCompilation.cpp
                              "${QRMCI_SOURCE_DIR}/src/PulseCompilation.cpp")
  target_include_directories(native-pulse-test
                             PRIVATE "${QRMCI_SOURCE_DIR}/include")
  target_compile_definitions(native-pulse-test PRIVATE MQSS_ENABLE_PULSE=1)
endif()
add_executable(native-pulse-opt opt.cpp)
target_link_libraries(native-pulse-opt PRIVATE MQSSPulseLowering MLIROptLib)
add_executable(native-pulse-translate translate.cpp)
target_link_libraries(native-pulse-translate PRIVATE MQSSPulseLowering
                                                     MLIRTranslateLib)
add_executable(native-pulse-analysis analysis.cpp)
target_link_libraries(native-pulse-analysis PRIVATE MQSSPulseLowering)
enable_testing()
find_package(Python3 REQUIRED COMPONENTS Interpreter)
add_test(
  NAME mqss_pulse_component_cli
  COMMAND
    "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/../tests/dialects/pulse/test_cli.py"
    "$<TARGET_FILE:native-pulse-opt>" "$<TARGET_FILE:native-pulse-translate>"
    "${CMAKE_CURRENT_SOURCE_DIR}/../tests/dialects/pulse/single.mlir")
set(MQSS_PULSE_BENCHMARK_DIR
    ""
    CACHE PATH "Directory with golden comparison fixtures")
set(MQSS_NVIDIA_PULSE_OPT
    ""
    CACHE FILEPATH "Optional NVIDIA pulse verifier executable")
if(MQSS_PULSE_BENCHMARK_DIR)
  add_test(
    NAME mqss_pulse_native_regression
    COMMAND
      "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/test_native.py"
      "${CMAKE_CURRENT_BINARY_DIR}" "${MQSS_PULSE_BENCHMARK_DIR}"
      ${MQSS_NVIDIA_PULSE_OPT})
endif()
