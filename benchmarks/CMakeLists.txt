# add CXX language support
enable_language(CXX)

# ------------------------------------------------------------------------------
# Interfaces Tests
# ------------------------------------------------------------------------------
set(INPUTS_DIR "${CMAKE_SOURCE_DIR}/benchmarks/input")

# create an executable in which the tests will be stored
add_executable(MQSSCIBenchmark bench_Compiler.cpp)

target_compile_definitions(MQSSCIBenchmark
                           PRIVATE MQSSCI_TEST_FIXTURE_DIR="${INPUTS_DIR}")

target_link_libraries(MQSSCIBenchmark PRIVATE mqss-ci::mqss-ci MQT::CoreQASM
                                              GTest::gtest_main)

target_compile_features(MQSSCIBenchmark PRIVATE cxx_std_20)
