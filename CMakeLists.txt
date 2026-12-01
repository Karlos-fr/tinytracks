# @file CMakeLists.txt
# @brief Socle de compilation et contrôle local obligatoire de TinyTracks.
cmake_minimum_required(VERSION 3.20)
project(TinyTracks LANGUAGES NONE)

# Python doit être exécuté sur la machine hôte, y compris en cross-compilation.
set(Python3_FIND_REGISTRY LAST)
find_package(Python3 3.10 REQUIRED COMPONENTS Interpreter)
execute_process(
    COMMAND "${Python3_EXECUTABLE}" -c "from tree_sitter import Language, Parser; import tree_sitter_cpp; Parser(Language(tree_sitter_cpp.language()))"
    RESULT_VARIABLE TINYTRACKS_DOC_DEPS
)
if(NOT TINYTRACKS_DOC_DEPS EQUAL 0)
    message(FATAL_ERROR "Installer les dépendances locales : ${Python3_EXECUTABLE} -m pip install -r ${CMAKE_CURRENT_SOURCE_DIR}/tools/requirements-dev.txt")
endif()

set(TINYTRACKS_RULES "${CMAKE_CURRENT_SOURCE_DIR}/tools/check_coding_rules.py")
set(TINYTRACKS_RULES_TESTS "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_coding_rules.py")

# ALL : le build normal échoue avant livraison si le contrôle échoue.
add_custom_target(check_coding_rules ALL
    COMMAND "${Python3_EXECUTABLE}" "${TINYTRACKS_RULES_TESTS}"
    COMMAND "${Python3_EXECUTABLE}" "${TINYTRACKS_RULES}" --root "${CMAKE_CURRENT_SOURCE_DIR}"
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    COMMENT "Contrôle local des règles d'écriture"
    VERBATIM
    USES_TERMINAL
)

# Lors de l'ajout d'une cible applicative, lui ajouter :
# add_dependencies(nom_de_la_cible check_coding_rules)

enable_testing()
add_test(NAME coding_rules_selftest COMMAND "${Python3_EXECUTABLE}" "${TINYTRACKS_RULES_TESTS}")
add_test(NAME coding_rules_sources COMMAND "${Python3_EXECUTABLE}" "${TINYTRACKS_RULES}" --root "${CMAKE_CURRENT_SOURCE_DIR}")

# Scène minimale P0.04, indépendante du jeu.
option(TINYTRACKS_SCENE_PROBE "Compiler et tester la scène minimale Raylib" OFF)
option(TINYTRACKS_GRAPHICS_PROBE "Compiler et tester les fonctions graphiques Raylib" OFF)
if(TINYTRACKS_SCENE_PROBE OR TINYTRACKS_GRAPHICS_PROBE)
    enable_language(CXX)
    if(ANDROID OR EMSCRIPTEN)
        enable_language(C)
        set(TINYTRACKS_RAYLIB_SOURCE_DIR "" CACHE PATH "Sources locales de Raylib 6.0")
        if(NOT EXISTS "${TINYTRACKS_RAYLIB_SOURCE_DIR}/CMakeLists.txt")
            message(FATAL_ERROR "Indiquer les sources Raylib 6.0 avec TINYTRACKS_RAYLIB_SOURCE_DIR.")
        endif()
        if(ANDROID)
            set(PLATFORM Android)
            if(TINYTRACKS_GRAPHICS_PROBE)
                set(GRAPHICS GRAPHICS_API_OPENGL_ES3)
            endif()
        else()
            set(PLATFORM Web)
            set(GRAPHICS GRAPHICS_API_OPENGL_ES3)
        endif()
        set(BUILD_EXAMPLES OFF)
        set(BUILD_SHARED_LIBS OFF)
        add_subdirectory("${TINYTRACKS_RAYLIB_SOURCE_DIR}" raylib EXCLUDE_FROM_ALL)
        if(ANDROID AND TINYTRACKS_GRAPHICS_PROBE)
            target_compile_definitions(raylib PRIVATE TINYTRACKS_ANDROID_CONTEXT_PROBE)
        endif()
    else()
        find_package(raylib 6.0 EXACT CONFIG REQUIRED)
    endif()
endif()

# Les deux sondes partagent l'empaquetage natif et la liaison propre à chaque cible.
function(tinytracks_add_probe target)
    if(ANDROID)
        add_library(${target} SHARED "tests/probes/${target}.cpp")
        # NativeActivity charge le point d'entrée par son nom.
        target_link_options(${target} PRIVATE -u ANativeActivity_onCreate)
    else()
        add_executable(${target} "tests/probes/${target}.cpp")
    endif()
    if(EMSCRIPTEN)
        set_target_properties(${target} PROPERTIES SUFFIX ".html")
        set(webShell "${CMAKE_CURRENT_SOURCE_DIR}/platforms/web/scene_shell.html")
        set_property(TARGET ${target} APPEND PROPERTY LINK_DEPENDS "${webShell}")
        target_link_options(${target} PRIVATE "SHELL:--shell-file \"${webShell}\"")
    endif()
    set_target_properties(${target} PROPERTIES
        CXX_STANDARD 23
        CXX_STANDARD_REQUIRED YES
        CXX_EXTENSIONS NO
    )
    target_link_libraries(${target} PRIVATE raylib)
    if(WIN32)
        # Le paquet statique Raylib 6.0 n'exporte pas sa dépendance WinMM.
        target_link_libraries(${target} PRIVATE winmm)
    endif()
    add_dependencies(${target} check_coding_rules)
endfunction()

if(TINYTRACKS_SCENE_PROBE)
    tinytracks_add_probe(scene_probe)
    if(NOT ANDROID AND NOT EMSCRIPTEN)
        add_test(NAME scene_probe COMMAND scene_probe --verify)
        set_tests_properties(scene_probe PROPERTIES TIMEOUT 20)
    endif()
endif()

if(TINYTRACKS_GRAPHICS_PROBE)
    tinytracks_add_probe(graphics_probe)
    set(TINYTRACKS_GRAPHICS_FIXTURE "${CMAKE_CURRENT_BINARY_DIR}/fixtures/p007.glb")
    add_custom_command(
        OUTPUT "${TINYTRACKS_GRAPHICS_FIXTURE}"
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/generate_graphics_fixture.py" "${TINYTRACKS_GRAPHICS_FIXTURE}" --emissive-texture
        DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/tools/generate_graphics_fixture.py"
        VERBATIM
    )
    add_custom_target(graphics_fixture DEPENDS "${TINYTRACKS_GRAPHICS_FIXTURE}")
    add_dependencies(graphics_probe graphics_fixture)
    if(EMSCRIPTEN)
        set_property(TARGET graphics_probe APPEND PROPERTY LINK_DEPENDS "${TINYTRACKS_GRAPHICS_FIXTURE}")
        target_link_options(graphics_probe PRIVATE "SHELL:--embed-file \"${TINYTRACKS_GRAPHICS_FIXTURE}@/p007.glb\"")
    elseif(ANDROID)
        target_link_libraries(graphics_probe PRIVATE GLESv3)
    else()
        add_test(NAME graphics_probe COMMAND graphics_probe "${TINYTRACKS_GRAPHICS_FIXTURE}")
        set_tests_properties(graphics_probe PROPERTIES TIMEOUT 20)
    endif()
endif()


# Les catalogues vérifiés sont intégrés au programme sur les quatre plateformes.
set(TINYTRACKS_CATALOG_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/assets/i18n")
set(TINYTRACKS_GENERATED_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated")
set(TINYTRACKS_CATALOG_TOOL "${CMAKE_CURRENT_SOURCE_DIR}/tools/verify_catalogs.py")
add_custom_target(check_catalogs ALL
    COMMAND "${Python3_EXECUTABLE}" "${TINYTRACKS_CATALOG_TOOL}"
        --root "${TINYTRACKS_CATALOG_ROOT}" --self-test
        --header "${TINYTRACKS_GENERATED_DIR}/i18n/catalog_data.hpp"
        --pseudo-output "${TINYTRACKS_GENERATED_DIR}/i18n/qps-ploc.json"
    BYPRODUCTS "${TINYTRACKS_GENERATED_DIR}/i18n/catalog_data.hpp"
               "${TINYTRACKS_GENERATED_DIR}/i18n/qps-ploc.json"
    VERBATIM)
add_test(NAME catalog_validation COMMAND "${Python3_EXECUTABLE}" "${TINYTRACKS_CATALOG_TOOL}"
    --root "${TINYTRACKS_CATALOG_ROOT}" --self-test)

# Cibles applicatives de P1.02, indépendantes des sondes de phase 0.
include(cmake/targets.cmake)
