# Provides libffi::libffi for the Wayland libraries: a target the including project already defines (for example
# libffi built with add_subdirectory), libffi's CMake package, or pkg-config. Used both by the build and by the
# installed WaylandConfig.cmake, so a static libwayland resolves libffi the same way its consumers do.

include_guard(GLOBAL)

if(NOT TARGET libffi::libffi)
    find_package(libffi CONFIG QUIET)
endif()
if(NOT TARGET libffi::libffi)
    find_package(PkgConfig QUIET)
    if(PKG_CONFIG_FOUND)
        pkg_check_modules(WAYLAND_LIBFFI QUIET IMPORTED_TARGET GLOBAL libffi)
    endif()
    if(TARGET PkgConfig::WAYLAND_LIBFFI)
        add_library(libffi::libffi ALIAS PkgConfig::WAYLAND_LIBFFI)
    endif()
endif()

if(TARGET libffi::libffi)
    set(Wayland_LIBFFI_FOUND TRUE)
else()
    set(Wayland_LIBFFI_FOUND FALSE)
endif()
