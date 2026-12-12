# CMake toolchain for QNX SDP 8.0 (aarch64le: Raspberry Pi 5 / QEMU ARM).
# Requires QNX Everywhere SDP 8.0 installed and qnxsdp-env.sh sourced
# (provides QNX_HOST / QNX_TARGET). Usage:
#   cmake -S . -B build-qnx-cmake -DCMAKE_TOOLCHAIN_FILE=cmake/qnx-aarch64.cmake
#   cmake --build build-qnx-cmake
set(CMAKE_SYSTEM_NAME QNX)
set(CMAKE_SYSTEM_PROCESSOR aarch64)
if(NOT DEFINED ENV{QNX_HOST} OR NOT DEFINED ENV{QNX_TARGET})
  message(FATAL_ERROR "QNX_HOST/QNX_TARGET unset: install QNX SDP 8.0 and source qnxsdp-env.sh")
endif()
set(CMAKE_C_COMPILER   "$ENV{QNX_HOST}/usr/bin/qcc")
set(CMAKE_CXX_COMPILER "$ENV{QNX_HOST}/usr/bin/q++")
set(CMAKE_C_COMPILER_TARGET   "gcc_ntoaarch64le")
set(CMAKE_CXX_COMPILER_TARGET "gcc_ntoaarch64le")
set(CMAKE_FIND_ROOT_PATH "$ENV{QNX_TARGET}")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
