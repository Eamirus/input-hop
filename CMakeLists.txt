cmake_minimum_required(VERSION 3.20)
project(InputHop LANGUAGES CXX RC)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

add_executable(InputHop WIN32
    src/main.cpp src/Bridge.cpp src/Hotspot.cpp
    src/Net.cpp src/Proxy.cpp src/SystemProxy.cpp src/Link.cpp src/Crypto.cpp src/HostInput.cpp src/GuestInput.cpp res/app.rc)

target_compile_definitions(InputHop PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN
    _WIN32_WINNT=0x0A00 WINVER=0x0A00)
target_link_libraries(InputHop PRIVATE
    ws2_32 wininet iphlpapi bcrypt winmm comctl32 shell32 ole32 user32 gdi32 advapi32 uuid windowsapp)

if(MSVC)
    target_compile_options(InputHop PRIVATE /W4 /utf-8)
    set_property(DIRECTORY PROPERTY VS_STARTUP_PROJECT InputHop)
    target_link_options(InputHop PRIVATE /MANIFEST:NO)
else()
    target_compile_options(InputHop PRIVATE -Wall -Wextra)
    target_link_options(InputHop PRIVATE -static -municode -s)
endif()
