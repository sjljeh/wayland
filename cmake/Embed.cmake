# Embeds a file as a C byte array, like src/embed.py.
#
#   cmake -DINPUT=<file> -DOUTPUT=<header> -DIDENTIFIER=<name> -P Embed.cmake
#
# writes "static const char <name>[] = { 0x.., ... };" to <header>.

foreach(variable IN ITEMS INPUT OUTPUT IDENTIFIER)
    if(NOT DEFINED ${variable})
        message(FATAL_ERROR "Embed.cmake: ${variable} is not set")
    endif()
endforeach()

file(READ "${INPUT}" contents HEX)
string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1, " bytes "${contents}")
file(WRITE "${OUTPUT}" "static const char ${IDENTIFIER}[] = {\n\t${bytes}\n};\n")
