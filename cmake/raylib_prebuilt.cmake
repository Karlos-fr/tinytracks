# @file raylib_prebuilt.cmake
# @brief Importe exclusivement le binaire officiel Raylib 6.0 Linux x64 épinglé.

set(TINYTRACKS_RAYLIB_PREBUILT_DIR "" CACHE PATH "Archive officielle Raylib 6.0 Linux x64 décompressée")
if(NOT TINYTRACKS_RAYLIB_PREBUILT_DIR)
    return()
endif()
if(CMAKE_CROSSCOMPILING OR NOT CMAKE_SYSTEM_NAME STREQUAL "Linux" OR
   NOT CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|amd64|AMD64)$")
    message(FATAL_ERROR "Le paquet Raylib précompilé est réservé à Linux x64 natif.")
endif()
if(FETCHCONTENT_SOURCE_DIR_TINYTRACKS_RAYLIB)
    message(FATAL_ERROR "Choisir soit les sources Raylib, soit le paquet précompilé.")
endif()

# Contrôler les trois fichiers réellement utilisés, pas uniquement leur nom de version.
set(raylibRoot "${TINYTRACKS_RAYLIB_PREBUILT_DIR}")
set(raylibBinary "${raylibRoot}/lib/libraylib.so.6.0.0")
set(raylibHeader "${raylibRoot}/include/raylib.h")
set(rlglHeader "${raylibRoot}/include/rlgl.h")
foreach(path IN ITEMS "${raylibBinary}" "${raylibHeader}" "${rlglHeader}")
    if(NOT EXISTS "${path}")
        message(FATAL_ERROR "Fichier Raylib officiel absent : ${path}")
    endif()
endforeach()
file(SHA256 "${raylibBinary}" binaryHash)
file(SHA256 "${raylibHeader}" headerHash)
file(SHA256 "${rlglHeader}" rlglHash)
if(NOT binaryHash STREQUAL "1041653dd5c1cb8c67494fa398a296520d3ffec20cf1bf71b1eaa4b96ac61aee" OR
   NOT headerHash STREQUAL "047e7255f93f8c34039cab906ad76136706b5c7b4c5b5b065d84141963ee9b6b" OR
   NOT rlglHash STREQUAL "1c9b802c219971dbf2ba9725fb8cea3f14616c039891810a2d31aa442aea4be3")
    message(FATAL_ERROR "Empreinte invalide du paquet officiel Raylib 6.0 Linux x64.")
endif()
add_library(raylib SHARED IMPORTED GLOBAL)
set_target_properties(raylib PROPERTIES
    IMPORTED_LOCATION "${raylibBinary}"
    INTERFACE_INCLUDE_DIRECTORIES "${raylibRoot}/include")
message(STATUS "Raylib : paquet officiel précompilé Linux x64 6.0, empreintes vérifiées.")
