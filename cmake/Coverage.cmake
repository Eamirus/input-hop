# Test coverage with llvm-cov. CMake calls lld-link itself, so the folder with the runtime is added by hand.
if(NOT CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
    message(FATAL_ERROR "INPUTHOP_COVERAGE needs clang")
endif()

execute_process(COMMAND ${CMAKE_CXX_COMPILER} -print-resource-dir
    OUTPUT_VARIABLE clangResources OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
file(TO_CMAKE_PATH "${clangResources}/lib/windows" clangLibs)

add_compile_options($<$<COMPILE_LANGUAGE:CXX>:-fprofile-instr-generate> $<$<COMPILE_LANGUAGE:CXX>:-fcoverage-mapping>)
add_link_options("/LIBPATH:${clangLibs}" clang_rt.profile-x86_64.lib)

set(INPUTHOP_COVERAGE_DIR "${PROJECT_BINARY_DIR}/coverage")
# %4m: up to four files, and every test process adds its numbers to one of them.
set(INPUTHOP_PROFILE_FILE "${INPUTHOP_COVERAGE_DIR}/raw/%4m.profraw")

# Called after the programs are defined. Targets:
#   coverage         runs the tests and makes the report
#   coverage-reset   forgets the previous run
#   coverage-report  makes the report from the tests that ran since then
function(inputhop_add_coverage_targets)
    cmake_path(GET CMAKE_CXX_COMPILER PARENT_PATH llvmBin)
    set(reset "${CMAKE_COMMAND}" -E rm -rf "${INPUTHOP_COVERAGE_DIR}")
    # InputHop is here only for the files that no test links, such as main.cpp: they must show as 0%, not disappear.
    set(report "${CMAKE_COMMAND}" "-DLLVM_BIN=${llvmBin}" "-DOUT=${INPUTHOP_COVERAGE_DIR}" "-DSOURCES=${PROJECT_SOURCE_DIR}/src"
        "-DTESTS=$<TARGET_FILE:InputHopTests>" "-DAPP=$<TARGET_FILE:InputHop>" -P "${PROJECT_SOURCE_DIR}/cmake/CoverageReport.cmake")

    add_custom_target(coverage-reset COMMAND ${reset} VERBATIM)
    add_custom_target(coverage-report COMMAND ${report} USES_TERMINAL VERBATIM)
    add_custom_target(coverage
        COMMAND ${reset}
        COMMAND "${CMAKE_CTEST_COMMAND}" --test-dir "${PROJECT_BINARY_DIR}" --output-on-failure --progress -j 4
        COMMAND ${report}
        USES_TERMINAL VERBATIM)
    add_dependencies(coverage InputHop InputHopTests)
    add_dependencies(coverage-report InputHop InputHopTests)
endfunction()
