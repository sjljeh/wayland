# CMake build for Wayland, equivalent to the Meson build (meson.build, src/, cursor/, egl/ and tests/).
#
# Options mirror meson_options.txt:
#   WAYLAND_BUILD_LIBRARIES   -Dlibraries   libwayland-client, -server, -cursor and -egl
#   WAYLAND_BUILD_SCANNER     -Dscanner     the wayland-scanner tool (needs expat)
#   WAYLAND_BUILD_TESTS       -Dtests       the test suite, registered with CTest
#   WAYLAND_DTD_VALIDATION    -Ddtd_validation   validate protocols against wayland.dtd in the scanner (needs libxml2)
#   WAYLAND_ICON_DIRECTORY    -Dicon_directory   cursor theme search path (defaults to <datadir>/icons)
# BUILD_SHARED_LIBS selects shared or static libraries. Documentation is not built by this port.
#
# The protocol code is generated with wayland-scanner. When cross-compiling, the scanner must run on the build
# machine, as with Meson's native wayland-scanner dependency: define an executable target Wayland::Scanner before
# adding this project, set WAYLAND_SCANNER_EXECUTABLE, or make a wayland-scanner of the same version findable. The
# scanner built here is used instead when it can run (native builds, or CMAKE_CROSSCOMPILING_EMULATOR).
#
# Targets: Wayland::Client, Wayland::Server, Wayland::Cursor, Wayland::Egl and Wayland::Scanner, from the build tree or
# from the installed WaylandConfig.cmake package. pkg-config files are installed as with Meson.

cmake_minimum_required(VERSION 3.27...4.3)

# The version has one source of truth: the project() call in meson.build.
file(READ "${CMAKE_CURRENT_LIST_DIR}/meson.build" _wayland_meson_build)
if(NOT _wayland_meson_build MATCHES "project\\([^)]*version: '([0-9]+\\.[0-9]+\\.[0-9]+)'")
    message(FATAL_ERROR "Could not read the Wayland version from meson.build")
endif()
set(_wayland_version "${CMAKE_MATCH_1}")
unset(_wayland_meson_build)

project(wayland
    VERSION ${_wayland_version}
    DESCRIPTION "Wayland protocol libraries and scanner"
    HOMEPAGE_URL "https://wayland.freedesktop.org/"
    LANGUAGES C)

if(NOT PROJECT_VERSION_MAJOR EQUAL 1)
    # Wayland 1.x.y produces lib*.so.0.x.y; a major version bump means an ABI break and new SONAMEs.
    message(FATAL_ERROR "We probably need to bump the SONAME of libwayland-server, -client and -cursor")
endif()

include(CheckCCompilerFlag)
include(CheckFunctionExists)
include(CheckIncludeFile)
include(CheckStructHasMember)
include(CheckSymbolExists)
include(CMakeDependentOption)
include(CMakePackageConfigHelpers)
include(GNUInstallDirs)

# The libraries need epoll, signalfd and timerfd: Linux natively, the BSDs through epoll-shim.
set(_wayland_libraries_default OFF)
if(CMAKE_SYSTEM_NAME MATCHES "^(Linux|Android|FreeBSD|OpenBSD|NetBSD|DragonFly)$")
    set(_wayland_libraries_default ON)
endif()
option(WAYLAND_BUILD_LIBRARIES "Build the Wayland libraries" ${_wayland_libraries_default})
option(WAYLAND_BUILD_SCANNER "Build wayland-scanner" ON)
option(WAYLAND_DTD_VALIDATION "Validate protocols against the DTD in wayland-scanner (requires libxml2)" ON)
cmake_dependent_option(WAYLAND_BUILD_TESTS "Build the test suite and register it with CTest" ON
                       "WAYLAND_BUILD_LIBRARIES;BUILD_TESTING;PROJECT_IS_TOP_LEVEL" OFF)
set(WAYLAND_ICON_DIRECTORY "" CACHE STRING "Cursor theme directory (defaults to ${CMAKE_INSTALL_DATADIR}/icons)")
option(WAYLAND_INSTALL "Install the libraries, headers, scanner, data files, pkg-config files and CMake package"
       ${PROJECT_IS_TOP_LEVEL})
set(WAYLAND_LIBFFI_SOURCE "" CACHE PATH
    "Optional path to a libffi CMake source tree to build via add_subdirectory() if libffi is not found")
option(WAYLAND_SCANNER_SKIP_VERSION_CHECK
       "Skip exact version verification for an external WAYLAND_SCANNER_EXECUTABLE" OFF)

if(NOT WAYLAND_BUILD_LIBRARIES AND NOT WAYLAND_BUILD_SCANNER)
    message(FATAL_ERROR "Either WAYLAND_BUILD_SCANNER or WAYLAND_BUILD_LIBRARIES is required")
endif()

# Meson defaults: C99, warning_level=2, and these extra flags where the compiler supports them.
set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_C_VISIBILITY_PRESET hidden)
if(NOT CMAKE_SYSTEM_NAME MATCHES "^(FreeBSD|OpenBSD)$")
    add_compile_definitions(_POSIX_C_SOURCE=200809L)
endif()
if(WIN32)
    # The scanner uses POSIX names (strdup, fileno) that the Microsoft UCRT marks deprecated.
    add_compile_definitions(_CRT_NONSTDC_NO_DEPRECATE _CRT_SECURE_NO_WARNINGS)
endif()
if(CMAKE_C_COMPILER_FRONTEND_VARIANT STREQUAL "MSVC")
    add_compile_options(/W3)
else()
    add_compile_options(-Wall -Wextra)
    foreach(_wayland_flag IN ITEMS -Wno-unused-parameter -Wstrict-prototypes -Wmissing-prototypes)
        string(MAKE_C_IDENTIFIER "WAYLAND_CC_HAS${_wayland_flag}" _wayland_flag_variable)
        check_c_compiler_flag(${_wayland_flag} ${_wayland_flag_variable})
        if(${_wayland_flag_variable})
            add_compile_options(${_wayland_flag})
        endif()
    endforeach()
endif()

# --- config.h ------------------------------------------------------------------------------------------------------

check_include_file(sys/prctl.h HAVE_SYS_PRCTL_H)
check_include_file(sys/procctl.h HAVE_SYS_PROCCTL_H)
check_include_file(sys/ucred.h HAVE_SYS_UCRED_H)
foreach(_wayland_function IN ITEMS accept4 mkostemp posix_fallocate ppoll prctl memfd_create mremap strndup gettid)
    string(TOUPPER "HAVE_${_wayland_function}" _wayland_variable)
    check_function_exists(${_wayland_function} ${_wayland_variable})
endforeach()
check_struct_has_member("struct xucred" cr_pid sys/ucred.h HAVE_XUCRED_CR_PID LANGUAGE C)
set(HAVE_BROKEN_MSG_CMSG_CLOEXEC FALSE)
if(CMAKE_SYSTEM_NAME STREQUAL "FreeBSD")
    message(CHECK_START "Checking whether MSG_CMSG_CLOEXEC works correctly")
    try_compile(_wayland_msg_cmsg_cloexec_works
        SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/cmake/probes/msg_cmsg_cloexec.c")
    if(_wayland_msg_cmsg_cloexec_works)
        message(CHECK_PASS "yes")
    else()
        message(CHECK_FAIL "no")
        set(HAVE_BROKEN_MSG_CMSG_CLOEXEC TRUE)
    endif()
endif()

configure_file(cmake/config.h.cmake "${PROJECT_BINARY_DIR}/config.h")
block()
    set(WAYLAND_VERSION "${PROJECT_VERSION}")
    set(WAYLAND_VERSION_MAJOR ${PROJECT_VERSION_MAJOR})
    set(WAYLAND_VERSION_MINOR ${PROJECT_VERSION_MINOR})
    set(WAYLAND_VERSION_MICRO ${PROJECT_VERSION_PATCH})
    configure_file(src/wayland-version.h.in "${PROJECT_BINARY_DIR}/src/wayland-version.h" @ONLY)
endblock()

# --- wayland-util ----------------------------------------------------------------------------------------------------

# Shared by the scanner and the libraries (Meson's static wayland-util, here an object library).
add_library(wayland-util OBJECT src/wayland-util.c)
target_include_directories(wayland-util PUBLIC
    "${PROJECT_BINARY_DIR}" "${PROJECT_SOURCE_DIR}/src" "${PROJECT_BINARY_DIR}/src")
set_target_properties(wayland-util PROPERTIES POSITION_INDEPENDENT_CODE ON)

# --- wayland-scanner -----------------------------------------------------------------------------------------------

if(WAYLAND_BUILD_SCANNER)
    if(NOT TARGET expat::expat AND NOT TARGET EXPAT::EXPAT)
        find_package(expat CONFIG QUIET)
        if(NOT TARGET expat::expat)
            find_package(EXPAT REQUIRED)
        endif()
    endif()

    add_executable(wayland-scanner src/scanner.c $<TARGET_OBJECTS:wayland-util>)
    target_include_directories(wayland-scanner PRIVATE
        "${PROJECT_BINARY_DIR}" "${PROJECT_SOURCE_DIR}/src" "${PROJECT_BINARY_DIR}/src" "${PROJECT_SOURCE_DIR}/protocol")
    target_link_libraries(wayland-scanner PRIVATE $<IF:$<TARGET_EXISTS:expat::expat>,expat::expat,EXPAT::EXPAT>)
    if((DEFINED expat_VERSION AND expat_VERSION VERSION_GREATER_EQUAL "2.9.0")
       OR (DEFINED EXPAT_VERSION_STRING AND EXPAT_VERSION_STRING VERSION_GREATER_EQUAL "2.9.0"))
        target_compile_definitions(wayland-scanner PRIVATE HAVE_EXPAT_64BIT_API=1)
    endif()
    # scanner.c reads its configuration from config.h without including it.
    target_compile_options(wayland-scanner PRIVATE
        "$<IF:$<C_COMPILER_FRONTEND_VARIANT:MSVC>,/FI${PROJECT_BINARY_DIR}/config.h,SHELL:-include ${PROJECT_BINARY_DIR}/config.h>")

    if(WAYLAND_DTD_VALIDATION)
        find_package(LibXml2 REQUIRED)
        add_custom_command(
            OUTPUT "${PROJECT_BINARY_DIR}/src/wayland.dtd.h"
            COMMAND "${CMAKE_COMMAND}" -DINPUT=${PROJECT_SOURCE_DIR}/protocol/wayland.dtd
                    -DOUTPUT=${PROJECT_BINARY_DIR}/src/wayland.dtd.h -DIDENTIFIER=wayland_dtd
                    -P "${PROJECT_SOURCE_DIR}/cmake/Embed.cmake"
            DEPENDS "${PROJECT_SOURCE_DIR}/protocol/wayland.dtd" "${PROJECT_SOURCE_DIR}/cmake/Embed.cmake"
            COMMENT "Embedding wayland.dtd"
            VERBATIM)
        target_sources(wayland-scanner PRIVATE "${PROJECT_BINARY_DIR}/src/wayland.dtd.h")
        target_compile_definitions(wayland-scanner PRIVATE HAVE_LIBXML=1)
        target_link_libraries(wayland-scanner PRIVATE LibXml2::LibXml2)
    endif()

    # C runtimes without getopt_long or <unistd.h> (Microsoft's) get the port's compatibility versions.
    check_include_file(unistd.h WAYLAND_HAVE_UNISTD_H)
    check_symbol_exists(getopt_long getopt.h WAYLAND_HAVE_GETOPT_LONG)
    if(NOT WAYLAND_HAVE_GETOPT_LONG)
        target_sources(wayland-scanner PRIVATE compat/getopt.c)
    endif()
    if(NOT WAYLAND_HAVE_GETOPT_LONG OR NOT WAYLAND_HAVE_UNISTD_H)
        target_include_directories(wayland-scanner PRIVATE compat)
    endif()

    if(NOT TARGET Wayland::Scanner)
        add_executable(Wayland::Scanner ALIAS wayland-scanner)
    endif()
endif()

# The scanner that generates this build's protocol code (Meson's wayland_scanner_for_build).
if(TARGET Wayland::Scanner AND NOT TARGET wayland-scanner)
    # Provided by the including project, typically a build-machine scanner when cross-compiling.
    set(_wayland_scanner Wayland::Scanner)
elseif(WAYLAND_BUILD_SCANNER AND (NOT CMAKE_CROSSCOMPILING OR CMAKE_CROSSCOMPILING_EMULATOR))
    set(_wayland_scanner wayland-scanner)
elseif(WAYLAND_BUILD_LIBRARIES)
    find_program(WAYLAND_SCANNER_EXECUTABLE wayland-scanner NO_CMAKE_FIND_ROOT_PATH
                 DOC "wayland-scanner that runs on the build machine")
    if(NOT WAYLAND_SCANNER_EXECUTABLE)
        message(FATAL_ERROR "Cross-compiling Wayland needs a wayland-scanner ${PROJECT_VERSION} that runs on the build "
                            "machine: set WAYLAND_SCANNER_EXECUTABLE or define a Wayland::Scanner executable target.")
    endif()
    if(NOT WAYLAND_SCANNER_SKIP_VERSION_CHECK)
        execute_process(COMMAND "${WAYLAND_SCANNER_EXECUTABLE}" --version
                        OUTPUT_VARIABLE _wayland_scanner_version ERROR_VARIABLE _wayland_scanner_version)
        if(NOT _wayland_scanner_version MATCHES "wayland-scanner ${PROJECT_VERSION}")
            message(FATAL_ERROR "${WAYLAND_SCANNER_EXECUTABLE} is not wayland-scanner ${PROJECT_VERSION}: "
                                "${_wayland_scanner_version}")
        endif()
    endif()
    add_executable(wayland_scanner_for_build IMPORTED)
    set_target_properties(wayland_scanner_for_build PROPERTIES IMPORTED_LOCATION "${WAYLAND_SCANNER_EXECUTABLE}")
    set(_wayland_scanner wayland_scanner_for_build)
    if(NOT TARGET Wayland::Scanner)
        add_executable(Wayland::Scanner IMPORTED GLOBAL)
        set_target_properties(Wayland::Scanner PROPERTIES IMPORTED_LOCATION "${WAYLAND_SCANNER_EXECUTABLE}")
    endif()
endif()

# wayland_generate(<output> <scanner arguments...> [INPUT <xml>]): runs the scanner on a protocol description.
function(wayland_generate output)
    cmake_parse_arguments(PARSE_ARGV 1 generate "" "INPUT" "")
    if(NOT generate_INPUT)
        set(generate_INPUT "${PROJECT_SOURCE_DIR}/protocol/wayland.xml")
    endif()
    cmake_path(GET output FILENAME name)
    add_custom_command(
        OUTPUT "${output}"
        COMMAND ${_wayland_scanner} -s ${generate_UNPARSED_ARGUMENTS} "${generate_INPUT}" "${output}"
        DEPENDS "${generate_INPUT}" ${_wayland_scanner}
        COMMENT "Generating ${name}"
        VERBATIM)
endfunction()

# --- Libraries -------------------------------------------------------------------------------------------------------

if(WAYLAND_BUILD_LIBRARIES)
    # epoll comes from epoll-shim on the BSDs.
    set(_wayland_epoll "")
    if(CMAKE_SYSTEM_NAME MATCHES "^(FreeBSD|OpenBSD)$")
        find_package(PkgConfig REQUIRED)
        pkg_check_modules(EPOLL_SHIM REQUIRED IMPORTED_TARGET epoll-shim)
        set(_wayland_epoll PkgConfig::EPOLL_SHIM)
    endif()

    if(NOT TARGET libffi::libffi)
        find_package(libffi CONFIG QUIET)
    endif()
    if(NOT TARGET libffi::libffi AND WAYLAND_LIBFFI_SOURCE)
        if(NOT EXISTS "${WAYLAND_LIBFFI_SOURCE}/CMakeLists.txt")
            message(FATAL_ERROR "WAYLAND_LIBFFI_SOURCE='${WAYLAND_LIBFFI_SOURCE}' does not contain a CMakeLists.txt")
        endif()
        set(FFI_BUILD_TESTING OFF CACHE BOOL "" FORCE)
        set(FFI_INSTALL ${WAYLAND_INSTALL} CACHE BOOL "" FORCE)
        add_subdirectory("${WAYLAND_LIBFFI_SOURCE}" "${CMAKE_CURRENT_BINARY_DIR}/_libffi")
    endif()
    include(cmake/WaylandFindLibffi.cmake)
    if(NOT TARGET libffi::libffi)
        message(FATAL_ERROR "The Wayland libraries need libffi (a libffi::libffi target, libffi's CMake package, "
                            "WAYLAND_LIBFFI_SOURCE, or pkg-config's libffi)")
    endif()

    block()
        if(NOT CMAKE_SYSTEM_NAME MATCHES "^(FreeBSD|OpenBSD)$")
            set(CMAKE_REQUIRED_DEFINITIONS -D_POSIX_C_SOURCE=200809L)
        endif()
        if(_wayland_epoll)
            set(CMAKE_REQUIRED_INCLUDES ${EPOLL_SHIM_INCLUDE_DIRS})
        endif()
        foreach(declaration IN ITEMS "sys/signalfd.h:SFD_CLOEXEC" "sys/timerfd.h:TFD_CLOEXEC" "time.h:CLOCK_MONOTONIC")
            string(REPLACE ":" ";" declaration "${declaration}")
            list(GET declaration 0 header)
            list(GET declaration 1 symbol)
            check_symbol_exists(${symbol} ${header} WAYLAND_HAVE_${symbol})
            if(NOT WAYLAND_HAVE_${symbol})
                message(FATAL_ERROR "${symbol} is needed to compile Wayland libraries")
            endif()
        endforeach()
    endblock()

    # clock_gettime lives in librt on older C libraries.
    set(_wayland_rt "")
    block(PROPAGATE _wayland_rt)
        if(NOT CMAKE_SYSTEM_NAME MATCHES "^(FreeBSD|OpenBSD)$")
            set(CMAKE_REQUIRED_DEFINITIONS -D_POSIX_C_SOURCE=200809L)
        endif()
        check_symbol_exists(clock_gettime time.h WAYLAND_HAVE_CLOCK_GETTIME)
        if(NOT WAYLAND_HAVE_CLOCK_GETTIME)
            find_library(WAYLAND_RT_LIBRARY rt REQUIRED)
            set(CMAKE_REQUIRED_LIBRARIES ${WAYLAND_RT_LIBRARY})
            check_symbol_exists(clock_gettime time.h WAYLAND_HAVE_CLOCK_GETTIME_IN_RT)
            if(NOT WAYLAND_HAVE_CLOCK_GETTIME_IN_RT)
                message(FATAL_ERROR "clock_gettime not found")
            endif()
            set(_wayland_rt rt)
        endif()
    endblock()

    # libm and the thread library, where the C library keeps them separately.
    find_library(WAYLAND_MATH_LIBRARY m)
    find_package(Threads)
    set(_wayland_math "")
    if(WAYLAND_MATH_LIBRARY)
        set(_wayland_math m)
    endif()
    set(_wayland_threads "")
    if(Threads_FOUND)
        set(_wayland_threads Threads::Threads)
    endif()

    # Meson's static wayland-private, shared by the client and server libraries and the tests.
    add_library(wayland-private OBJECT src/connection.c src/wayland-os.c)
    target_link_libraries(wayland-private PUBLIC wayland-util libffi::libffi ${_wayland_epoll} ${_wayland_rt})
    set_target_properties(wayland-private PROPERTIES POSITION_INDEPENDENT_CODE ON)

    set(_wayland_generated "${PROJECT_BINARY_DIR}/src")
    wayland_generate("${_wayland_generated}/wayland-server-protocol.h" server-header)
    wayland_generate("${_wayland_generated}/wayland-server-protocol-core.h" server-header -c)
    wayland_generate("${_wayland_generated}/wayland-client-protocol.h" client-header)
    wayland_generate("${_wayland_generated}/wayland-client-protocol-core.h" client-header -c)
    wayland_generate("${_wayland_generated}/wayland-protocol.c" public-code)
    # Targets in other directories (the tests) cannot build these outputs themselves; they depend on this target.
    add_custom_target(wayland-protocol DEPENDS
        "${_wayland_generated}/wayland-server-protocol.h"
        "${_wayland_generated}/wayland-server-protocol-core.h"
        "${_wayland_generated}/wayland-client-protocol.h"
        "${_wayland_generated}/wayland-client-protocol-core.h"
        "${_wayland_generated}/wayland-protocol.c")

    set(_wayland_library_version "0.${PROJECT_VERSION_MINOR}.${PROJECT_VERSION_PATCH}")
    set(_wayland_public_includes
        "$<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/src>"
        "$<BUILD_INTERFACE:${PROJECT_BINARY_DIR}/src>"
        "$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>")

    add_library(wayland-server
        src/wayland-server.c
        src/wayland-shm.c
        src/event-loop.c
        "${_wayland_generated}/wayland-protocol.c"
        "${_wayland_generated}/wayland-server-protocol.h"
        "${_wayland_generated}/wayland-server-protocol-core.h"
        $<TARGET_OBJECTS:wayland-private>
        $<TARGET_OBJECTS:wayland-util>)
    target_include_directories(wayland-server PUBLIC ${_wayland_public_includes} PRIVATE "${PROJECT_BINARY_DIR}")
    target_link_libraries(wayland-server
        PUBLIC ${_wayland_math} ${_wayland_threads}
        PRIVATE libffi::libffi ${_wayland_epoll} ${_wayland_rt})
    set_target_properties(wayland-server PROPERTIES VERSION ${_wayland_library_version} SOVERSION 0 EXPORT_NAME Server)
    add_library(Wayland::Server ALIAS wayland-server)

    add_library(wayland-client
        src/wayland-client.c
        "${_wayland_generated}/wayland-protocol.c"
        "${_wayland_generated}/wayland-client-protocol.h"
        "${_wayland_generated}/wayland-client-protocol-core.h"
        $<TARGET_OBJECTS:wayland-private>
        $<TARGET_OBJECTS:wayland-util>)
    target_include_directories(wayland-client PUBLIC ${_wayland_public_includes} PRIVATE "${PROJECT_BINARY_DIR}")
    target_link_libraries(wayland-client
        PUBLIC ${_wayland_math} ${_wayland_threads}
        PRIVATE libffi::libffi ${_wayland_epoll})
    set_target_properties(wayland-client PROPERTIES VERSION ${_wayland_library_version} SOVERSION 0 EXPORT_NAME Client)
    add_library(Wayland::Client ALIAS wayland-client)

    # --- wayland-cursor ---
    set(_wayland_icon_directory "${WAYLAND_ICON_DIRECTORY}")
    if(NOT _wayland_icon_directory)
        set(_wayland_icon_directory "${CMAKE_INSTALL_FULL_DATADIR}/icons")
    endif()
    add_library(wayland-cursor cursor/wayland-cursor.c cursor/os-compatibility.c cursor/xcursor.c)
    target_include_directories(wayland-cursor
        PUBLIC "$<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/cursor>" "$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>"
        PRIVATE "${PROJECT_BINARY_DIR}")
    target_compile_definitions(wayland-cursor PRIVATE "ICONDIR=\"${_wayland_icon_directory}\"")
    target_link_libraries(wayland-cursor PUBLIC wayland-client)
    set_target_properties(wayland-cursor PROPERTIES VERSION ${_wayland_library_version} SOVERSION 0 EXPORT_NAME Cursor)
    add_library(Wayland::Cursor ALIAS wayland-cursor)

    # --- wayland-egl ---
    add_library(wayland-egl egl/wayland-egl.c "${_wayland_generated}/wayland-client-protocol.h")
    target_include_directories(wayland-egl
        PUBLIC "$<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/egl>" "$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>"
        PRIVATE "${PROJECT_SOURCE_DIR}/src" "${PROJECT_BINARY_DIR}/src")
    set_target_properties(wayland-egl PROPERTIES
        VERSION ${PROJECT_VERSION} SOVERSION ${PROJECT_VERSION_MAJOR} EXPORT_NAME Egl)
    add_library(Wayland::Egl ALIAS wayland-egl)
endif()

# --- Tests ---------------------------------------------------------------------------------------------------------

if(PROJECT_IS_TOP_LEVEL)
    include(CTest)
endif()
if(WAYLAND_BUILD_TESTS)
    add_subdirectory(tests)
endif()

# --- Install -------------------------------------------------------------------------------------------------------

if(NOT WAYLAND_INSTALL)
    return()
endif()

set(_wayland_package_dir "${CMAKE_INSTALL_LIBDIR}/cmake/Wayland")
set(_wayland_pkgdatadir "${CMAKE_INSTALL_DATADIR}/wayland")
set(_wayland_targets "")

if(WAYLAND_BUILD_SCANNER)
    list(APPEND _wayland_targets wayland-scanner)
    set_target_properties(wayland-scanner PROPERTIES EXPORT_NAME Scanner)
    install(FILES wayland-scanner.mk protocol/wayland.xml protocol/wayland.dtd DESTINATION "${_wayland_pkgdatadir}")
    install(FILES wayland-scanner.m4 DESTINATION "${CMAKE_INSTALL_DATADIR}/aclocal")
endif()
if(WAYLAND_BUILD_LIBRARIES)
    list(APPEND _wayland_targets wayland-server wayland-client wayland-cursor wayland-egl)
    install(FILES
        src/wayland-util.h
        src/wayland-server.h
        src/wayland-server-core.h
        src/wayland-client.h
        src/wayland-client-core.h
        "${PROJECT_BINARY_DIR}/src/wayland-version.h"
        "${PROJECT_BINARY_DIR}/src/wayland-server-protocol.h"
        "${PROJECT_BINARY_DIR}/src/wayland-client-protocol.h"
        cursor/wayland-cursor.h
        egl/wayland-egl.h
        egl/wayland-egl-core.h
        egl/wayland-egl-backend.h
        DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}")
    install(FILES cmake/WaylandFindLibffi.cmake DESTINATION "${_wayland_package_dir}")
endif()

install(TARGETS ${_wayland_targets} EXPORT WaylandTargets
    RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}"
    LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}"
    ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}")
install(EXPORT WaylandTargets NAMESPACE Wayland:: DESTINATION "${_wayland_package_dir}")
configure_package_config_file(cmake/WaylandConfig.cmake.in "${PROJECT_BINARY_DIR}/WaylandConfig.cmake"
                              INSTALL_DESTINATION "${_wayland_package_dir}")
write_basic_package_version_file("${PROJECT_BINARY_DIR}/WaylandConfigVersion.cmake" COMPATIBILITY SameMajorVersion)
install(FILES "${PROJECT_BINARY_DIR}/WaylandConfig.cmake" "${PROJECT_BINARY_DIR}/WaylandConfigVersion.cmake"
        DESTINATION "${_wayland_package_dir}")

# pkg-config files, matching Meson's pkgconfig.generate calls.
include(cmake/WaylandPkgConfig.cmake)
set(_wayland_pkg_variables
    "datarootdir=\${prefix}/${CMAKE_INSTALL_DATADIR}"
    "pkgdatadir=\${pc_sysrootdir}\${datarootdir}/${PROJECT_NAME}")
set(_wayland_private_libs "")
if(Threads_FOUND AND CMAKE_THREAD_LIBS_INIT)
    list(APPEND _wayland_private_libs ${CMAKE_THREAD_LIBS_INIT})
endif()
if(WAYLAND_BUILD_SCANNER)
    wayland_pkg_config(wayland-scanner
        NAME "Wayland Scanner" DESCRIPTION "Wayland scanner" VERSION ${PROJECT_VERSION}
        VARIABLES ${_wayland_pkg_variables} "wayland_scanner=\${bindir}/wayland-scanner")
endif()
if(WAYLAND_BUILD_LIBRARIES)
    set(_wayland_math_flag "")
    if(WAYLAND_MATH_LIBRARY)
        set(_wayland_math_flag -lm)
    endif()
    wayland_pkg_config(wayland-server
        NAME "Wayland Server" DESCRIPTION "Server side implementation of the Wayland protocol" VERSION ${PROJECT_VERSION}
        LIBS -lwayland-server ${_wayland_math_flag} LIBS_PRIVATE ${_wayland_private_libs} REQUIRES_PRIVATE libffi
        VARIABLES ${_wayland_pkg_variables})
    wayland_pkg_config(wayland-client
        NAME "Wayland Client" DESCRIPTION "Wayland client side library" VERSION ${PROJECT_VERSION}
        LIBS -lwayland-client ${_wayland_math_flag} LIBS_PRIVATE ${_wayland_private_libs} REQUIRES_PRIVATE libffi
        VARIABLES ${_wayland_pkg_variables})
    wayland_pkg_config(wayland-cursor
        NAME "Wayland Cursor" DESCRIPTION "Wayland cursor helper library" VERSION ${PROJECT_VERSION}
        LIBS -lwayland-cursor REQUIRES_PRIVATE wayland-client)
    wayland_pkg_config(wayland-egl
        NAME "wayland-egl" DESCRIPTION "Frontend wayland-egl library" VERSION 18.1.0
        LIBS -lwayland-egl REQUIRES wayland-client)
    wayland_pkg_config(wayland-egl-backend
        NAME "wayland-egl-backend" DESCRIPTION "Backend wayland-egl interface" VERSION 3)
endif()
