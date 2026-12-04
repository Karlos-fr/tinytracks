# @file quality.cmake
# @brief Configure les contrôles de qualité optionnels des cibles propres.

option(TINYTRACKS_FORMAT_CHECK "Vérifier le formatage clang-format" OFF)
option(TINYTRACKS_CLANG_TIDY "Analyser les cibles propres avec clang-tidy" OFF)
option(TINYTRACKS_SANITIZERS "Instrumenter les cibles natives avec ASan et UBSan" OFF)

if(TINYTRACKS_FORMAT_CHECK)
    find_program(TINYTRACKS_CLANG_FORMAT_EXECUTABLE NAMES clang-format-20 clang-format REQUIRED)
    file(GLOB_RECURSE tinytracksFormatSources CONFIGURE_DEPENDS
        "${PROJECT_SOURCE_DIR}/src/*.cpp" "${PROJECT_SOURCE_DIR}/src/*.hpp"
        "${PROJECT_SOURCE_DIR}/tests/*.cpp" "${PROJECT_SOURCE_DIR}/tests/*.hpp")
    add_custom_target(check_format ALL
        COMMAND "${TINYTRACKS_CLANG_FORMAT_EXECUTABLE}" --dry-run --Werror ${tinytracksFormatSources}
        VERBATIM)
endif()
if(TINYTRACKS_CLANG_TIDY)
    find_program(TINYTRACKS_CLANG_TIDY_EXECUTABLE NAMES clang-tidy-20 clang-tidy REQUIRED)
endif()

# @brief Configure les diagnostics et l'instrumentation d'une cible C++ propre.
# @param target Nom de la cible à instrumenter.
# @return Aucun (void).
function(tinytracks_apply_quality target)
    # Options réservées au C et au C++ : le compilateur de ressources Windows (icône de
    # l'exécutable, platforms/windows/tinytracks.rc) les refuserait.
    if(MSVC)
        target_compile_options(${target} PRIVATE "$<$<COMPILE_LANGUAGE:C,CXX>:/W4;/utf-8>")
    elseif(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(${target} PRIVATE "$<$<COMPILE_LANGUAGE:C,CXX>:-Wall;-Wextra;-Wpedantic>")
    endif()
    if(TINYTRACKS_FORMAT_CHECK)
        add_dependencies(${target} check_format)
    endif()
    if(TINYTRACKS_CLANG_TIDY)
        set_property(TARGET ${target} PROPERTY CXX_CLANG_TIDY "${TINYTRACKS_CLANG_TIDY_EXECUTABLE};--warnings-as-errors=*")
    endif()
    if(TINYTRACKS_SANITIZERS)
        if(CMAKE_CROSSCOMPILING OR MSVC OR NOT CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
            message(FATAL_ERROR "ASan/UBSan : utiliser GCC ou Clang natif, hors ABI MSVC.")
        endif()
        target_compile_options(${target} PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
        # Propager les runtimes aux consommateurs des bibliothèques statiques.
        target_link_options(${target} PUBLIC -fsanitize=address,undefined)
    endif()
endfunction()
