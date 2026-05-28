cmake_minimum_required(VERSION 3.15)
project(chrony C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

# Include source directory for header resolution
include_directories(${CMAKE_SOURCE_DIR})

# MSVC warning suppression
if(MSVC)
    add_compile_options(/W3 /wd4996 /wd4244 /wd4267 /wd4018 /wd4101 /wd4013 /wd4090)
endif()

# Common compile definitions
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

# Windows link libraries
set(WIN_LIBRARIES
    ws2_32
    advapi32
    iphlpapi
    bcrypt
    shell32
)

# Optional: OpenSSL for NTS support
find_package(OpenSSL QUIET)

# NTS source files (only if OpenSSL found)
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

# ---------------------------------------------------------------------------
# chronyd (daemon)
# ---------------------------------------------------------------------------
set(CHRONYD_SOURCES
    # Core sources from Makefile.in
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
    # EXTRA_OBJS for Windows
    sys_generic.c
    sys_windows.c
    cmdmon.c
    manual.c
    pktlength.c
    refclock.c
    refclock_shm.c
    refclock_sock.c
    hwclock.c
    hash_intmd5.c
    # Compatibility sources
    compat_glob.c
    getopt.c
)

add_executable(chronyd ${CHRONYD_SOURCES} ${NTS_SOURCES})
target_compile_definitions(chronyd PRIVATE ${COMMON_DEFINITIONS})
target_link_libraries(chronyd PRIVATE ${WIN_LIBRARIES})

if(OpenSSL_FOUND)
    target_compile_definitions(chronyd PRIVATE FEAT_NTS)
    target_link_libraries(chronyd PRIVATE OpenSSL::SSL OpenSSL::Crypto)
endif()

# ---------------------------------------------------------------------------
# chronyc (client)
# ---------------------------------------------------------------------------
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
target_compile_definitions(chronyc PRIVATE
    WINNT
    FEAT_IPV6
    _CRT_SECURE_NO_WARNINGS
    NOMINMAX
    _WINSOCK_DEPRECATED_NO_WARNINGS
    FD_SETSIZE=1024
)
target_link_libraries(chronyc PRIVATE ${WIN_LIBRARIES})

# ---------------------------------------------------------------------------
# chronyw (web interface)
# ---------------------------------------------------------------------------

# Pack web files into C source
set(PACKED_FS_C ${CMAKE_BINARY_DIR}/packed_fs.c)
set(WEB_FILES
    ${CMAKE_SOURCE_DIR}/web/index.html
    ${CMAKE_SOURCE_DIR}/web/style.css
    ${CMAKE_SOURCE_DIR}/web/app.js
)
add_custom_command(
    OUTPUT ${PACKED_FS_C}
    COMMAND ${CMAKE_COMMAND} -E env python ${CMAKE_SOURCE_DIR}/pack_web.py ${PACKED_FS_C}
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
target_compile_definitions(chronyw PRIVATE
    WINNT
    FEAT_IPV6
    _CRT_SECURE_NO_WARNINGS
    NOMINMAX
    _WINSOCK_DEPRECATED_NO_WARNINGS
    FD_SETSIZE=1024
    MG_ENABLE_PACKED_FS=1
)
target_link_libraries(chronyw PRIVATE ${WIN_LIBRARIES})
