# wayland_pkg_config(<filebase> NAME <name> DESCRIPTION <text> VERSION <version>
#                    [LIBS <flag>...] [LIBS_PRIVATE <flag>...] [REQUIRES <module>...] [REQUIRES_PRIVATE <module>...]
#                    [VARIABLES <name=value>...])
#
# Writes and installs <filebase>.pc in the layout Meson's pkgconfig.generate produces.

include_guard(GLOBAL)
include(GNUInstallDirs)

function(wayland_pkg_config filebase)
    cmake_parse_arguments(PARSE_ARGV 1 pc "" "NAME;DESCRIPTION;VERSION"
                          "LIBS;LIBS_PRIVATE;REQUIRES;REQUIRES_PRIVATE;VARIABLES")

    # Paths relative to ${prefix} keep the file relocatable; absolute install directories are used as given.
    foreach(kind IN ITEMS BINDIR LIBDIR INCLUDEDIR)
        if(IS_ABSOLUTE "${CMAKE_INSTALL_${kind}}")
            set(${kind} "${CMAKE_INSTALL_${kind}}")
        else()
            set(${kind} "\${prefix}/${CMAKE_INSTALL_${kind}}")
        endif()
    endforeach()

    set(content "prefix=${CMAKE_INSTALL_PREFIX}\n")
    string(APPEND content "includedir=${INCLUDEDIR}\n")
    string(APPEND content "libdir=${LIBDIR}\n")
    string(APPEND content "bindir=${BINDIR}\n")
    foreach(variable IN LISTS pc_VARIABLES)
        string(APPEND content "${variable}\n")
    endforeach()
    string(APPEND content "\nName: ${pc_NAME}\nDescription: ${pc_DESCRIPTION}\nVersion: ${pc_VERSION}\n")
    if(pc_REQUIRES)
        list(JOIN pc_REQUIRES ", " requires)
        string(APPEND content "Requires: ${requires}\n")
    endif()
    if(pc_REQUIRES_PRIVATE)
        list(JOIN pc_REQUIRES_PRIVATE ", " requires)
        string(APPEND content "Requires.private: ${requires}\n")
    endif()
    if(pc_LIBS)
        list(JOIN pc_LIBS " " libs)
        string(APPEND content "Libs: -L\${libdir} ${libs}\n")
    endif()
    if(pc_LIBS_PRIVATE)
        list(JOIN pc_LIBS_PRIVATE " " libs)
        string(APPEND content "Libs.private: ${libs}\n")
    endif()
    string(APPEND content "Cflags: -I\${includedir}\n")

    file(GENERATE OUTPUT "${PROJECT_BINARY_DIR}/pkgconfig/${filebase}.pc" CONTENT "${content}")
    install(FILES "${PROJECT_BINARY_DIR}/pkgconfig/${filebase}.pc" DESTINATION "${CMAKE_INSTALL_LIBDIR}/pkgconfig")
endfunction()
