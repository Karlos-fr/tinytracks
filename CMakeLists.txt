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
