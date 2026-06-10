cmake_minimum_required(VERSION 3.15)
project(chrony C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

# NOTE: Do NOT use include_directories(${CMAKE_SOURCE_DIR}) globally,
# as it causes chrony's sched.h to mask the system <sched.h> on QNX.
# Internal includes use #include "file.h" syntax which resolves correctly
# from the source file's own directory.

# ============================================================================
# Platform detection and configuration
# ============================================================================

if(CMAKE_SYSTEM_NAME STREQUAL "QNX")
    # QNX Neutrino platform
    set(QNX_BUILD TRUE)
    message(STATUS "Building for QNX Neutrino")
elseif(WIN32 OR MINGW)
    # Windows (MSVC or MinGW)
    set(WIN_BUILD TRUE)
    message(STATUS "Building for Windows")
else()
    # Generic Unix/Linux
    set(UNIX_BUILD TRUE)
    message(STATUS "Building for Unix/Linux")
endif()

# ============================================================================
# Compiler-specific options
# ============================================================================

if(WIN_BUILD)
    if(MSVC)
        add_compile_options(/W3 /wd4996 /wd4244 /wd4267 /wd4018 /wd4101 /wd4013 /wd4090)
    endif()
elseif(QNX_BUILD)
    # QNX aarch64 compiler options - match the qgptp pattern
    add_compile_options(-O2 -fomit-frame-pointer -Wall)
else()
    add_compile_options(-Wall)
endif()

# ============================================================================
# Platform-specific compile definitions
# ============================================================================

if(WIN_BUILD)
    set(COMMON_DEFINITIONS
        WINNT
        FEAT_CMDMON
        FEAT_REFCLOCK
        FEAT_IPV6
        FEAT_DEBUG
        HAVE_IN_PKTINFO
        HAVE_IN6_PKTINFO
        _CRT_SECURE_NO_WARNINGS
        NOMINMAX
        _WINSOCK_DEPRECATED_NO_WARNINGS
        FD_SETSIZE=1024
    )
    set(PLATFORM_LIBRARIES
        ws2_32
        advapi32
        iphlpapi
        bcrypt
        shell32
    )
elseif(QNX_BUILD)
    set(COMMON_DEFINITIONS
        QNX
        FEAT_CMDMON
        FEAT_REFCLOCK
        FEAT_IPV6
        FEAT_DEBUG
        HAVE_IN_PKTINFO
        HAVE_IN6_PKTINFO
        HAVE_CLOCK_GETTIME
        HAVE_PTHREAD_SETSCHEDPARAM
        HAVE_MLOCKALL
        USE_PTHREAD_ASYNCDNS
    )
    set(PLATFORM_LIBRARIES
        socket
        m
    )
else()
    set(COMMON_DEFINITIONS
        LINUX
        FEAT_CMDMON
        FEAT_REFCLOCK
        FEAT_IPV6
        FEAT_DEBUG
        HAVE_IN_PKTINFO
        HAVE_IN6_PKTINFO
        HAVE_CLOCK_GETTIME
        HAVE_PTHREAD_SETSCHEDPARAM
    )
    set(PLATFORM_LIBRARIES
        pthread
        m
        rt
    )
endif()

# ============================================================================
# Optional: OpenSSL for NTS support (Windows/Unix only for now)
# ============================================================================

if(NOT QNX_BUILD)
    find_package(OpenSSL QUIET)
endif()

set(NTS_SOURCES)
if(OpenSSL_FOUND)
    set(NTS_SOURCES
        nts_ke_client.c
        nts_ke_server.c
        nts_ke_session.c
        nts_ntp_auth.c
        nts_ntp_client.c
        nts_ntp_server.c
    )
    message(STATUS "OpenSSL found - NTS support enabled")
else()
    message(STATUS "OpenSSL not found - NTS support disabled")
endif()

# ============================================================================
# Source file lists
# ============================================================================

# Core sources (common across all platforms)
set(CORE_SOURCES
    addrfilt.c
    array.c
    clientlog.c
    cmdparse.c
    conf.c
    keys.c
    leapdb.c
    local.c
    logging.c
    main.c
    memory.c
    nameserv.c
    nameserv_async.c
    ntp_auth.c
    ntp_core.c
    ntp_ext.c
    ntp_io.c
    ntp_sources.c
    quantiles.c
    reference.c
    regress.c
    rtc.c
    samplefilt.c
    sched.c
    socket.c
    sources.c
    sourcestats.c
    stubs.c
    smooth.c
    sys.c
    sys_null.c
    tempcomp.c
    util.c
    sys_generic.c
    cmdmon.c
    manual.c
    pktlength.c
    refclock.c
    refclock_sock.c
    hwclock.c
    hash_intmd5.c
    compat_glob.c
    getopt.c
)

# Platform-specific sources for chronyd
if(WIN_BUILD)
    set(CHRONYD_PLATFORM_SOURCES
        sys_windows.c
    )
elseif(QNX_BUILD)
    set(CHRONYD_PLATFORM_SOURCES
        sys_qnx.c
        sys_posix.c
    )
else()
    set(CHRONYD_PLATFORM_SOURCES
        sys_linux.c
        sys_posix.c
    )
endif()

# ============================================================================
# chronyd (daemon)
# ============================================================================

add_executable(chronyd ${CORE_SOURCES} ${CHRONYD_PLATFORM_SOURCES} ${NTS_SOURCES})
target_compile_definitions(chronyd PRIVATE ${COMMON_DEFINITIONS})
target_link_libraries(chronyd PRIVATE ${PLATFORM_LIBRARIES})

if(OpenSSL_FOUND)
    target_compile_definitions(chronyd PRIVATE FEAT_NTS)
    target_link_libraries(chronyd PRIVATE OpenSSL::SSL OpenSSL::Crypto)
endif()

# ============================================================================
# chronyc (client)
# ============================================================================

set(CHRONYC_SOURCES
    array.c
    client.c
    cmdparse.c
    getdate.c
    memory.c
    nameserv.c
    pktlength.c
    socket.c
    util.c
    hash_intmd5.c
    getopt.c
)

add_executable(chronyc ${CHRONYC_SOURCES})
if(WIN_BUILD)
    target_compile_definitions(chronyc PRIVATE
        WINNT
        FEAT_IPV6
        _CRT_SECURE_NO_WARNINGS
        NOMINMAX
        _WINSOCK_DEPRECATED_NO_WARNINGS
        FD_SETSIZE=1024
    )
elseif(QNX_BUILD)
    target_compile_definitions(chronyc PRIVATE
        QNX
        FEAT_IPV6
    )
else()
    target_compile_definitions(chronyc PRIVATE
        LINUX
        FEAT_IPV6
    )
endif()
target_link_libraries(chronyc PRIVATE ${PLATFORM_LIBRARIES})

# ============================================================================
# sys2phc (QNX only)
# ============================================================================

if(QNX_BUILD)
    add_executable(sys2phc sys2phc.c)
    target_compile_definitions(sys2phc PRIVATE QNX)
    target_link_libraries(sys2phc PRIVATE ${PLATFORM_LIBRARIES})
endif()

# ============================================================================
# chronyw (web interface) - Windows and QNX
# ============================================================================

if(WIN_BUILD OR QNX_BUILD)
    # Pack web files into C source
    set(PACKED_FS_C ${CMAKE_BINARY_DIR}/packed_fs.c)
    set(WEB_FILES
        ${CMAKE_SOURCE_DIR}/web/index.html
        ${CMAKE_SOURCE_DIR}/web/style.css
        ${CMAKE_SOURCE_DIR}/web/app.js
    )

    # Use python3 on QNX/Linux, python on Windows
    if(QNX_BUILD)
        set(PYTHON_EXE python3)
    else()
        set(PYTHON_EXE python)
    endif()

    add_custom_command(
        OUTPUT ${PACKED_FS_C}
        COMMAND ${CMAKE_COMMAND} -E env ${PYTHON_EXE} ${CMAKE_SOURCE_DIR}/pack_web.py ${PACKED_FS_C}
        DEPENDS ${WEB_FILES} ${CMAKE_SOURCE_DIR}/pack_web.py
        COMMENT "Packing web files into packed_fs.c"
    )

    set(CHRONYW_SOURCES
        chronyw.c
        chronyc_embedded.c
        array.c
        cmdparse.c
        getdate.c
        memory.c
        nameserv.c
        pktlength.c
        socket.c
        util.c
        hash_intmd5.c
        getopt.c
        third_party/mongoose/mongoose.c
        ${PACKED_FS_C}
    )

    add_executable(chronyw ${CHRONYW_SOURCES})
    target_include_directories(chronyw PRIVATE ${CMAKE_SOURCE_DIR})

    if(WIN_BUILD)
        target_compile_definitions(chronyw PRIVATE
            WINNT
            FEAT_IPV6
            _CRT_SECURE_NO_WARNINGS
            NOMINMAX
            _WINSOCK_DEPRECATED_NO_WARNINGS
            FD_SETSIZE=1024
            MG_ENABLE_PACKED_FS=1
        )
    elseif(QNX_BUILD)
        target_compile_definitions(chronyw PRIVATE
            QNX
            FEAT_IPV6
            MG_ARCH=MG_ARCH_UNIX
            MG_ENABLE_PACKED_FS=1
        )
    endif()
    target_link_libraries(chronyw PRIVATE ${PLATFORM_LIBRARIES})
endif()
