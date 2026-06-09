# CMake toolchain file for QNX Neutrino aarch64 (SA8155P)
# Modeled after the mcuService arm64-wm.cmake toolchain

cmake_minimum_required(VERSION 3.15)

# ============================================================================
# Platform identification
# ============================================================================
set(CMAKE_SYSTEM_NAME QNX)
set(CMAKE_SYSTEM_VERSION 1)
set(CMAKE_SYSTEM_PROCESSOR aarch64)

set(CARROTX_PLATFORM aarch64le)

# ============================================================================
# QNX SDK path detection
# ============================================================================
if(NOT DEFINED QNX_BUILD_PATH AND DEFINED ENV{QNX_BUILD_PATH})
    set(QNX_BUILD_PATH $ENV{QNX_BUILD_PATH})
endif()

if(NOT DEFINED QNX_BUILD_PATH)
    message(FATAL_ERROR "QNX_BUILD_PATH is not set. Please set it to the QNX SDP root directory.")
endif()

message(STATUS "QNX_BUILD_PATH: ${QNX_BUILD_PATH}")

# QNX 7.0/7.1 target paths
set(SDKINSTALLDIR ${QNX_BUILD_PATH}/target/qnx7)

set(QNX_USR_INC ${SDKINSTALLDIR}/usr/include)
set(QNX_USR_LIB ${SDKINSTALLDIR}/${CARROTX_PLATFORM}/usr/lib)
set(QNX_LIB     ${SDKINSTALLDIR}/${CARROTX_PLATFORM}/lib)

# ============================================================================
# Cross compiler settings
# ============================================================================
set(CMAKE_C_COMPILER   ${QNX_BUILD_PATH}/host/linux/x86_64/usr/bin/ntoaarch64-gcc)
set(CMAKE_CXX_COMPILER ${QNX_BUILD_PATH}/host/linux/x86_64/usr/bin/ntoaarch64-g++)

set(CMAKE_AR      ${QNX_BUILD_PATH}/host/linux/x86_64/usr/bin/ntoaarch64-ar)
set(CMAKE_LINKER  ${QNX_BUILD_PATH}/host/linux/x86_64/usr/bin/ntoaarch64-ld)
set(CMAKE_NM      ${QNX_BUILD_PATH}/host/linux/x86_64/usr/bin/ntoaarch64-nm)
set(CMAKE_OBJCOPY ${QNX_BUILD_PATH}/host/linux/x86_64/usr/bin/ntoaarch64-objcopy)
set(CMAKE_OBJDUMP ${QNX_BUILD_PATH}/host/linux/x86_64/usr/bin/ntoaarch64-objdump)
set(CMAKE_RANLIB  ${QNX_BUILD_PATH}/host/linux/x86_64/usr/bin/ntoaarch64-ranlib)
set(CMAKE_STRIP   ${QNX_BUILD_PATH}/host/linux/x86_64/usr/bin/ntoaarch64-strip)

# ============================================================================
# Compiler and linker flags
# ============================================================================
set(CMAKE_C_FLAGS_INIT "-lc --sysroot=${SDKINSTALLDIR} -O2 -fomit-frame-pointer -Wall -D_QNX_SOURCE")
set(CMAKE_CXX_FLAGS_INIT "-lc --sysroot=${SDKINSTALLDIR} -O2 -fomit-frame-pointer -Wall -D_QNX_SOURCE")

set(CMAKE_C_LINK_FLAGS_INIT "")
set(CMAKE_CXX_LINK_FLAGS_INIT "")

set(CMAKE_EXE_LINKER_FLAGS_INIT "")

# ============================================================================
# Search paths
# ============================================================================
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)

include_directories(${QNX_USR_INC})
link_directories(${QNX_USR_LIB} ${QNX_LIB})
