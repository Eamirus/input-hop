# AddressSanitizer for clang-cl. CMake calls lld-link itself, so the runtime is linked by hand.
if(NOT CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
    message(FATAL_ERROR "INPUTHOP_ASAN needs clang")
endif()

execute_process(COMMAND ${CMAKE_CXX_COMPILER} -print-resource-dir
    OUTPUT_VARIABLE clangResources OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
file(TO_CMAKE_PATH "${clangResources}/lib/windows" INPUTHOP_ASAN_DIR)
set(INPUTHOP_ASAN_DLL "${INPUTHOP_ASAN_DIR}/clang_rt.asan_dynamic-x86_64.dll")
if(NOT EXISTS "${INPUTHOP_ASAN_DLL}")
    message(FATAL_ERROR "No AddressSanitizer runtime at ${INPUTHOP_ASAN_DLL}")
endif()

add_compile_options(-fsanitize=address)
add_link_options("/LIBPATH:${INPUTHOP_ASAN_DIR}" clang_rt.asan_dynamic-x86_64.lib
    /WHOLEARCHIVE:clang_rt.asan_static_runtime_thunk-x86_64.lib)
