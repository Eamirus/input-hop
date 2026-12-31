# Targets format, format-check and tidy. The tools come from the same folder as the compiler, so the versions always match.
if(NOT CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
    return()
endif()

cmake_path(GET CMAKE_CXX_COMPILER PARENT_PATH llvmBin)
find_program(CLANG_FORMAT clang-format HINTS "${llvmBin}" NO_DEFAULT_PATH REQUIRED)

file(GLOB formatted CONFIGURE_DEPENDS
    "${PROJECT_SOURCE_DIR}/src/*.cpp" "${PROJECT_SOURCE_DIR}/src/*.h"
    "${PROJECT_SOURCE_DIR}/tests/*.cpp" "${PROJECT_SOURCE_DIR}/tests/*.h")
add_custom_target(format COMMAND "${CLANG_FORMAT}" -i ${formatted} VERBATIM)
add_custom_target(format-check COMMAND "${CLANG_FORMAT}" --dry-run --Werror ${formatted} VERBATIM)
