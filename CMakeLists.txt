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
if(TINYTRACKS_SCENE_PROBE)
    enable_language(CXX)
    if(ANDROID OR EMSCRIPTEN)
        enable_language(C)
        set(TINYTRACKS_RAYLIB_SOURCE_DIR "" CACHE PATH "Sources locales de Raylib 6.0")
        if(NOT EXISTS "${TINYTRACKS_RAYLIB_SOURCE_DIR}/CMakeLists.txt")
            message(FATAL_ERROR "Indiquer les sources Raylib 6.0 avec TINYTRACKS_RAYLIB_SOURCE_DIR.")
        endif()
        if(ANDROID)
            set(PLATFORM Android)
        else()
            set(PLATFORM Web)
            set(GRAPHICS GRAPHICS_API_OPENGL_ES3)
        endif()
        set(BUILD_EXAMPLES OFF)
        set(BUILD_SHARED_LIBS OFF)
        add_subdirectory("${TINYTRACKS_RAYLIB_SOURCE_DIR}" raylib EXCLUDE_FROM_ALL)
        if(ANDROID)
            add_library(scene_probe SHARED tests/probes/scene_probe.cpp)
            # NativeActivity charge ce symbole par son nom. Forcer son extraction de l'archive.
            target_link_options(scene_probe PRIVATE -u ANativeActivity_onCreate)
        else()
            add_executable(scene_probe tests/probes/scene_probe.cpp)
            set_target_properties(scene_probe PROPERTIES SUFFIX ".html")
            set(SCENE_WEB_SHELL "${CMAKE_CURRENT_SOURCE_DIR}/platforms/web/scene_shell.html")
            set_property(TARGET scene_probe APPEND PROPERTY LINK_DEPENDS "${SCENE_WEB_SHELL}")
            target_link_options(scene_probe PRIVATE "SHELL:--shell-file \"${SCENE_WEB_SHELL}\"")
        endif()
    else()
        find_package(raylib 6.0 EXACT CONFIG REQUIRED)
        add_executable(scene_probe tests/probes/scene_probe.cpp)
    endif()
    set_target_properties(scene_probe PROPERTIES
        CXX_STANDARD 23
        CXX_STANDARD_REQUIRED YES
        CXX_EXTENSIONS NO
    )
    target_link_libraries(scene_probe PRIVATE raylib)
    if(WIN32)
        # Le paquet statique Raylib 6.0 n'exporte pas sa dépendance WinMM.
        target_link_libraries(scene_probe PRIVATE winmm)
    endif()
    add_dependencies(scene_probe check_coding_rules)
    if(NOT ANDROID AND NOT EMSCRIPTEN)
        add_test(NAME scene_probe COMMAND scene_probe --verify)
        set_tests_properties(scene_probe PROPERTIES TIMEOUT 20)
    endif()
endif()

# Sonde expérimentale desktop P0.07, indépendante du jeu.
# N'est activée qu'après installation locale de Raylib 6.0.
option(TINYTRACKS_GRAPHICS_PROBE "Compiler et tester la sonde graphique desktop" OFF)
if(TINYTRACKS_GRAPHICS_PROBE)
    enable_language(CXX)
    find_package(raylib 6.0 CONFIG REQUIRED)
    add_executable(graphics_probe tests/probes/graphics_probe.cpp)
    set_target_properties(graphics_probe PROPERTIES
        CXX_STANDARD 23
        CXX_STANDARD_REQUIRED YES
        CXX_EXTENSIONS NO
    )
    target_link_libraries(graphics_probe PRIVATE raylib)
    add_dependencies(graphics_probe check_coding_rules)
    set(TINYTRACKS_GRAPHICS_FIXTURE "${CMAKE_CURRENT_BINARY_DIR}/fixtures/p007.glb")
    add_custom_command(
        OUTPUT "${TINYTRACKS_GRAPHICS_FIXTURE}"
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/generate_graphics_fixture.py" "${TINYTRACKS_GRAPHICS_FIXTURE}"
        DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/tools/generate_graphics_fixture.py"
        VERBATIM
    )
    add_custom_target(graphics_fixture DEPENDS "${TINYTRACKS_GRAPHICS_FIXTURE}")
    add_dependencies(graphics_probe graphics_fixture)
    add_test(NAME graphics_probe COMMAND graphics_probe "${TINYTRACKS_GRAPHICS_FIXTURE}")
endif()
