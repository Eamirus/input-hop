# Usage: cmake -DLLVM_BIN= -DOUT= -DSOURCES= -DTESTS= -DAPP= -P CoverageReport.cmake
file(GLOB raw "${OUT}/raw/*.profraw")
if(NOT raw)
    message(FATAL_ERROR "No tests have run yet: nothing in ${OUT}/raw")
endif()

set(profile "${OUT}/tests.profdata")
execute_process(COMMAND "${LLVM_BIN}/llvm-profdata" merge -sparse ${raw} -o "${profile}" COMMAND_ERROR_IS_FATAL ANY)

set(input "${TESTS}" -object "${APP}" "-instr-profile=${profile}")
execute_process(COMMAND "${LLVM_BIN}/llvm-cov" show ${input} -format=html "-output-dir=${OUT}/html" -show-branches=count
    "-project-title=InputHop" "${SOURCES}" COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND "${LLVM_BIN}/llvm-cov" export ${input} -format=lcov "${SOURCES}"
    OUTPUT_FILE "${OUT}/coverage.info" COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND "${LLVM_BIN}/llvm-cov" report ${input} "${SOURCES}" COMMAND_ERROR_IS_FATAL ANY)
message(STATUS "Report: ${OUT}/html/index.html")
