# @file targets.cmake
# @brief Déclare les bibliothèques du jeu (domaine, cœur, rendu, session, application), ses
#        tests et leurs dépendances, toutes reliées au contrôle documentaire.

option(TINYTRACKS_BUILD_CORE "Compiler le cœur indépendant du GPU" OFF)
option(TINYTRACKS_BUILD_APP "Compiler le socle applicatif et Raylib" OFF)
option(TINYTRACKS_BUILD_TESTS "Compiler les tests natifs Catch2" OFF)
option(TINYTRACKS_LINUX_UI_TEST "Activer la recette graphique X11 isolée sous Linux" OFF)
if(TINYTRACKS_LINUX_UI_TEST AND (NOT CMAKE_SYSTEM_NAME STREQUAL "Linux" OR NOT TINYTRACKS_BUILD_APP OR NOT TINYTRACKS_BUILD_TESTS OR CMAKE_CROSSCOMPILING))
    message(FATAL_ERROR "La recette UI exige un build Linux natif avec application et tests.")
endif()

if(TINYTRACKS_BUILD_APP AND (TINYTRACKS_SCENE_PROBE OR TINYTRACKS_GRAPHICS_PROBE))
    message(FATAL_ERROR "Utiliser des dossiers de build distincts pour le jeu et les sondes P0.")
endif()
if(TINYTRACKS_BUILD_TESTS AND (ANDROID OR EMSCRIPTEN))
    message(FATAL_ERROR "Les tests Catch2 sont exécutés sur une chaîne native distincte.")
endif()
if(NOT (TINYTRACKS_BUILD_CORE OR TINYTRACKS_BUILD_APP OR TINYTRACKS_BUILD_TESTS))
    return()
endif()

enable_language(CXX)
include(FetchContent)
include("${PROJECT_SOURCE_DIR}/cmake/quality.cmake")

# Versions épinglées au commit exact, pas à une branche ou un tag mutable.
set(JSON_BuildTests OFF CACHE BOOL "Tests propres à nlohmann/json" FORCE)
set(JSON_Install OFF CACHE BOOL "Installation propre à nlohmann/json" FORCE)
FetchContent_Declare(tinytracks_json
    GIT_REPOSITORY https://github.com/nlohmann/json.git
    GIT_TAG 55f93686c01528224f448c19128836e7df245f72 # v3.12.0
    UPDATE_DISCONNECTED TRUE
)
FetchContent_MakeAvailable(tinytracks_json)

# @brief Applique le standard et le contrôle documentaire à une cible propre.
# @param target Nom de la cible CMake.
# @return Aucun (void).
function(tinytracks_configure_target target)
    set_target_properties(${target} PROPERTIES
        CXX_STANDARD 23
        CXX_STANDARD_REQUIRED YES
        CXX_EXTENSIONS NO
    )
    add_dependencies(${target} check_coding_rules check_catalogs check_rail_catalog)
    target_include_directories(${target} PRIVATE "${TINYTRACKS_GENERATED_DIR}")
    tinytracks_apply_quality(${target})
endfunction()

# Domaine pur : voies, simulation, monde et persistance des circuits. Il n'inclut ni réglages,
# ni interface, ni éditeur ; seul le contrat de stockage de platform/common/services.hpp lui est
# visible.
add_library(tinytracks_domain STATIC
    "${PROJECT_SOURCE_DIR}/src/core/project_info.cpp"
    "${PROJECT_SOURCE_DIR}/src/persistence/circuit_file.cpp"
    "${PROJECT_SOURCE_DIR}/src/persistence/circuit_store.cpp"
    "${PROJECT_SOURCE_DIR}/src/railway/bridges.cpp"
    "${PROJECT_SOURCE_DIR}/src/railway/decor.cpp"
    "${PROJECT_SOURCE_DIR}/src/railway/demo_circuit.cpp"
    "${PROJECT_SOURCE_DIR}/src/railway/placed_rail_list.cpp"
    "${PROJECT_SOURCE_DIR}/src/railway/rail_catalog.cpp"
    "${PROJECT_SOURCE_DIR}/src/railway/rail_editor.cpp"
    "${PROJECT_SOURCE_DIR}/src/railway/rail_network.cpp"
    "${PROJECT_SOURCE_DIR}/src/railway/road.cpp"
    "${PROJECT_SOURCE_DIR}/src/railway/route_geometry.cpp"
    "${PROJECT_SOURCE_DIR}/src/railway/supports.cpp"
    "${PROJECT_SOURCE_DIR}/src/railway/turnout_board.cpp"
    "${PROJECT_SOURCE_DIR}/src/simulation/crash_effects.cpp"
    "${PROJECT_SOURCE_DIR}/src/simulation/derailment.cpp"
    "${PROJECT_SOURCE_DIR}/src/simulation/steam_exhaust.cpp"
    "${PROJECT_SOURCE_DIR}/src/simulation/simulation.cpp"
    "${PROJECT_SOURCE_DIR}/src/simulation/steam_motion.cpp"
    "${PROJECT_SOURCE_DIR}/src/simulation/traffic.cpp"
    "${PROJECT_SOURCE_DIR}/src/simulation/train.cpp"
    "${PROJECT_SOURCE_DIR}/src/world/garland.cpp"
    "${PROJECT_SOURCE_DIR}/src/world/level_crossing.cpp"
    "${PROJECT_SOURCE_DIR}/src/world/traffic_light.cpp"
    "${PROJECT_SOURCE_DIR}/src/world/seasons.cpp"
    "${PROJECT_SOURCE_DIR}/src/world/trees.cpp"
    "${PROJECT_SOURCE_DIR}/src/world/weather.cpp")
target_include_directories(tinytracks_domain PUBLIC "${PROJECT_SOURCE_DIR}/src")
target_link_libraries(tinytracks_domain PUBLIC nlohmann_json::nlohmann_json)
set_target_properties(tinytracks_domain PROPERTIES POSITION_INDEPENDENT_CODE ON)
tinytracks_configure_target(tinytracks_domain)

# Cœur sans GPU : réglages, raccourcis, éditeur et interface au-dessus du domaine, qu'il expose.
add_library(tinytracks_core STATIC
    "${PROJECT_SOURCE_DIR}/src/editor/editor_controller.cpp"
    "${PROJECT_SOURCE_DIR}/src/platform/common/keyboard_bindings.cpp"
    "${PROJECT_SOURCE_DIR}/src/settings/key_bindings.cpp"
    "${PROJECT_SOURCE_DIR}/src/settings/settings.cpp"
    "${PROJECT_SOURCE_DIR}/src/settings/settings_store.cpp"
    "${PROJECT_SOURCE_DIR}/src/ui/options_menu.cpp"
    "${PROJECT_SOURCE_DIR}/src/ui/options_menu_layout.cpp"
    "${PROJECT_SOURCE_DIR}/src/ui/options_menu_text.cpp"
    "${PROJECT_SOURCE_DIR}/src/ui/sky_clock.cpp"
    "${PROJECT_SOURCE_DIR}/src/ui/speedometer.cpp"
    "${PROJECT_SOURCE_DIR}/src/ui/toolbar.cpp"
    "${PROJECT_SOURCE_DIR}/src/ui/toolbar_text.cpp")
target_include_directories(tinytracks_core PUBLIC "${PROJECT_SOURCE_DIR}/src")
target_link_libraries(tinytracks_core PUBLIC tinytracks_domain)
set_target_properties(tinytracks_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
tinytracks_configure_target(tinytracks_core)

# Logique pure du rendu « jouet » (P5.A) : ambiances, qualité, cadrage des ombres, facteurs de
# matière et normales plates. Sans Raylib, elle est testée sans GPU.
add_library(tinytracks_render_logic STATIC
    "${PROJECT_SOURCE_DIR}/src/rendering/contemplation.cpp"
    "${PROJECT_SOURCE_DIR}/src/rendering/day_cycle.cpp"
    "${PROJECT_SOURCE_DIR}/src/rendering/flat_normals.cpp"
    "${PROJECT_SOURCE_DIR}/src/rendering/glb_prefetch.cpp"
    "${PROJECT_SOURCE_DIR}/src/rendering/instance_data.cpp"
    "${PROJECT_SOURCE_DIR}/src/rendering/material_factors.cpp"
    "${PROJECT_SOURCE_DIR}/src/rendering/palette_mesh.cpp"
    "${PROJECT_SOURCE_DIR}/src/rendering/shadow_fit.cpp"
    "${PROJECT_SOURCE_DIR}/src/rendering/toy_look.cpp"
    "${PROJECT_SOURCE_DIR}/src/rendering/vehicle_lights.cpp"
    "${PROJECT_SOURCE_DIR}/src/rendering/view_volume.cpp"
    "${PROJECT_SOURCE_DIR}/src/rendering/loading_queue.cpp"
    "${PROJECT_SOURCE_DIR}/src/rendering/loading_screen.cpp"
    "${PROJECT_SOURCE_DIR}/src/rendering/snow_tracks.cpp"
    "${PROJECT_SOURCE_DIR}/src/rendering/weather_look.cpp"
    "${PROJECT_SOURCE_DIR}/src/rendering/vertex_blend.cpp")
target_include_directories(tinytracks_render_logic PUBLIC "${PROJECT_SOURCE_DIR}/src")
target_link_libraries(tinytracks_render_logic PUBLIC nlohmann_json::nlohmann_json)
# Préchargement des GLB par un fil de travail (glb_prefetch.cpp), hors Web : la compilation
# Emscripten du jeu n'active pas les fils, le code y lit chaque fichier à la demande.
if(NOT EMSCRIPTEN)
    find_package(Threads REQUIRED)
    target_link_libraries(tinytracks_render_logic PUBLIC Threads::Threads)
endif()
set_target_properties(tinytracks_render_logic PROPERTIES POSITION_INDEPENDENT_CODE ON)
tinytracks_configure_target(tinytracks_render_logic)

# Session de jeu sans GPU : orchestration d'une image, réglages, circuits, monde vivant, retours
# de l'édition, gestes et contemplation. Elle s'appuie sur le cœur et sur la logique de rendu
# (ambiances du cycle jour/nuit, traces dans la neige, réalisateur de la contemplation).
add_library(tinytracks_session STATIC
    "${PROJECT_SOURCE_DIR}/src/app/circuit_service.cpp"
    "${PROJECT_SOURCE_DIR}/src/app/contemplation_mode.cpp"
    "${PROJECT_SOURCE_DIR}/src/app/edit_feedback.cpp"
    "${PROJECT_SOURCE_DIR}/src/app/game_session.cpp"
    "${PROJECT_SOURCE_DIR}/src/app/pointer_gestures.cpp"
    "${PROJECT_SOURCE_DIR}/src/app/rolling_stock_tool.cpp"
    "${PROJECT_SOURCE_DIR}/src/app/settings_session.cpp"
    "${PROJECT_SOURCE_DIR}/src/app/world_life.cpp")
target_include_directories(tinytracks_session PUBLIC "${PROJECT_SOURCE_DIR}/src")
target_link_libraries(tinytracks_session PUBLIC tinytracks_core tinytracks_render_logic)
set_target_properties(tinytracks_session PROPERTIES POSITION_INDEPENDENT_CODE ON)
tinytracks_configure_target(tinytracks_session)

if(TINYTRACKS_BUILD_TESTS)
    set(CATCH_BUILD_TESTING OFF CACHE BOOL "Tests propres à Catch2" FORCE)
    set(CATCH_INSTALL_DOCS OFF CACHE BOOL "Documentation Catch2" FORCE)
    set(CATCH_INSTALL_EXTRAS OFF CACHE BOOL "Extras Catch2" FORCE)
    FetchContent_Declare(tinytracks_catch2
        GIT_REPOSITORY https://github.com/catchorg/Catch2.git
        GIT_TAG 2b60af89e23d28eefc081bc930831ee9d45ea58b # v3.8.1
        UPDATE_DISCONNECTED TRUE
    )
    FetchContent_MakeAvailable(tinytracks_catch2)
    if(MSVC)
        # Catch2 n'exige que C++14 et MSVC n'ajoute alors aucun /std : la bibliothèque est compilée
        # sans StringMaker<std::string_view>, que les tests (C++23) référencent. Même standard
        # des deux côtés pour que la détection de string_view soit identique.
        set_target_properties(Catch2 Catch2WithMain PROPERTIES
            CXX_STANDARD 23
            CXX_STANDARD_REQUIRED YES
            CXX_EXTENSIONS NO)
    endif()
    # Les en-têtes de Catch2 sont tiers, y compris quand son checkout se trouve sous src/.
    get_target_property(catch2Includes Catch2 INTERFACE_INCLUDE_DIRECTORIES)
    set_property(TARGET Catch2 APPEND PROPERTY INTERFACE_SYSTEM_INCLUDE_DIRECTORIES
        "${catch2Includes}")
    # Aides réservées aux tests (chaîne de présentation du catalogue), hors du jeu.
    add_library(tinytracks_test_support STATIC "${PROJECT_SOURCE_DIR}/tests/support/catalog_showcase.cpp")
    target_include_directories(tinytracks_test_support PUBLIC "${PROJECT_SOURCE_DIR}/tests")
    target_link_libraries(tinytracks_test_support PUBLIC tinytracks_domain)
    tinytracks_configure_target(tinytracks_test_support)

    add_executable(tinytracks_tests "${PROJECT_SOURCE_DIR}/tests/unit/project_info_test.cpp")
    target_link_libraries(tinytracks_tests PRIVATE tinytracks_core Catch2::Catch2)
    tinytracks_configure_target(tinytracks_tests)
    add_test(NAME tinytracks_core_tests COMMAND tinytracks_tests)

    add_executable(tinytracks_headless_tests "${PROJECT_SOURCE_DIR}/tests/unit/phase1_headless.cpp")
    target_link_libraries(tinytracks_headless_tests PRIVATE tinytracks_core)
    tinytracks_configure_target(tinytracks_headless_tests)
    add_test(NAME tinytracks_headless_tests COMMAND tinytracks_headless_tests
        "${CMAKE_CURRENT_BINARY_DIR}/fixtures/phase1-headless")

    add_executable(tinytracks_session_tests "${PROJECT_SOURCE_DIR}/tests/unit/session_test.cpp")
    target_link_libraries(tinytracks_session_tests PRIVATE tinytracks_session)
    tinytracks_configure_target(tinytracks_session_tests)
    add_test(NAME tinytracks_session_tests COMMAND tinytracks_session_tests
        "${PROJECT_SOURCE_DIR}/assets/rail_catalog.json")

    add_executable(tinytracks_toolbar_tests "${PROJECT_SOURCE_DIR}/tests/unit/toolbar_test.cpp")
    target_link_libraries(tinytracks_toolbar_tests PRIVATE tinytracks_core)
    tinytracks_configure_target(tinytracks_toolbar_tests)
    add_test(NAME tinytracks_toolbar_tests COMMAND tinytracks_toolbar_tests)

    add_executable(tinytracks_settings_tests "${PROJECT_SOURCE_DIR}/tests/unit/settings_test.cpp")
    target_link_libraries(tinytracks_settings_tests PRIVATE tinytracks_core)
    tinytracks_configure_target(tinytracks_settings_tests)
    add_test(NAME tinytracks_settings_tests COMMAND tinytracks_settings_tests)

    add_executable(tinytracks_options_menu_tests
        "${PROJECT_SOURCE_DIR}/tests/unit/options_menu_test.cpp")
    target_link_libraries(tinytracks_options_menu_tests PRIVATE tinytracks_core)
    tinytracks_configure_target(tinytracks_options_menu_tests)
    add_test(NAME tinytracks_options_menu_tests COMMAND tinytracks_options_menu_tests)

    add_executable(tinytracks_speedometer_tests
        "${PROJECT_SOURCE_DIR}/tests/unit/speedometer_test.cpp")
    target_link_libraries(tinytracks_speedometer_tests PRIVATE tinytracks_core)
    tinytracks_configure_target(tinytracks_speedometer_tests)
    add_test(NAME tinytracks_speedometer_tests COMMAND tinytracks_speedometer_tests)

    add_executable(tinytracks_platform_tests "${PROJECT_SOURCE_DIR}/tests/unit/platform_services_test.cpp")
    target_link_libraries(tinytracks_platform_tests PRIVATE tinytracks_core)
    tinytracks_configure_target(tinytracks_platform_tests)
    add_test(NAME tinytracks_platform_tests COMMAND tinytracks_platform_tests)

    add_executable(tinytracks_rail_pose_tests "${PROJECT_SOURCE_DIR}/tests/unit/rail_pose_test.cpp")
    target_link_libraries(tinytracks_rail_pose_tests PRIVATE tinytracks_core)
    tinytracks_configure_target(tinytracks_rail_pose_tests)
    add_test(NAME tinytracks_rail_pose_tests COMMAND tinytracks_rail_pose_tests)

    add_executable(tinytracks_rail_catalog_tests "${PROJECT_SOURCE_DIR}/tests/unit/rail_catalog_test.cpp")
    target_link_libraries(tinytracks_rail_catalog_tests PRIVATE tinytracks_core)
    tinytracks_configure_target(tinytracks_rail_catalog_tests)
    add_test(NAME tinytracks_rail_catalog_tests COMMAND tinytracks_rail_catalog_tests
        "${PROJECT_SOURCE_DIR}/assets/rail_catalog.json")

    add_executable(tinytracks_placed_rail_tests
        "${PROJECT_SOURCE_DIR}/tests/unit/placed_rail_list_test.cpp")
    target_link_libraries(tinytracks_placed_rail_tests PRIVATE tinytracks_core)
    tinytracks_configure_target(tinytracks_placed_rail_tests)
    add_test(NAME tinytracks_placed_rail_tests COMMAND tinytracks_placed_rail_tests)

    add_executable(tinytracks_catalog_showcase_tests
        "${PROJECT_SOURCE_DIR}/tests/unit/catalog_showcase_test.cpp")
    target_link_libraries(tinytracks_catalog_showcase_tests PRIVATE tinytracks_core tinytracks_test_support)
    tinytracks_configure_target(tinytracks_catalog_showcase_tests)
    add_test(NAME tinytracks_catalog_showcase_tests COMMAND tinytracks_catalog_showcase_tests
        "${PROJECT_SOURCE_DIR}/assets/rail_catalog.json")

    add_executable(tinytracks_rail_editor_tests
        "${PROJECT_SOURCE_DIR}/tests/unit/rail_editor_test.cpp")
    target_link_libraries(tinytracks_rail_editor_tests PRIVATE tinytracks_core tinytracks_test_support)
    tinytracks_configure_target(tinytracks_rail_editor_tests)
    add_test(NAME tinytracks_rail_editor_tests COMMAND tinytracks_rail_editor_tests
        "${PROJECT_SOURCE_DIR}/assets/rail_catalog.json")

    add_executable(tinytracks_rail_network_tests
        "${PROJECT_SOURCE_DIR}/tests/unit/rail_network_test.cpp")
    target_link_libraries(tinytracks_rail_network_tests PRIVATE tinytracks_core)
    tinytracks_configure_target(tinytracks_rail_network_tests)
    add_test(NAME tinytracks_rail_network_tests COMMAND tinytracks_rail_network_tests
        "${PROJECT_SOURCE_DIR}/assets/rail_catalog.json")

    add_executable(tinytracks_route_geometry_tests
        "${PROJECT_SOURCE_DIR}/tests/unit/route_geometry_test.cpp")
    target_link_libraries(tinytracks_route_geometry_tests PRIVATE tinytracks_core)
    tinytracks_configure_target(tinytracks_route_geometry_tests)
    add_test(NAME tinytracks_route_geometry_tests COMMAND tinytracks_route_geometry_tests
        "${PROJECT_SOURCE_DIR}/assets/rail_catalog.json")

    add_executable(tinytracks_demo_circuit_tests
        "${PROJECT_SOURCE_DIR}/tests/unit/demo_circuit_test.cpp")
    target_link_libraries(tinytracks_demo_circuit_tests PRIVATE tinytracks_core)
    tinytracks_configure_target(tinytracks_demo_circuit_tests)
    add_test(NAME tinytracks_demo_circuit_tests COMMAND tinytracks_demo_circuit_tests
        "${PROJECT_SOURCE_DIR}/assets/rail_catalog.json")

    add_executable(tinytracks_editor_controller_tests
        "${PROJECT_SOURCE_DIR}/tests/unit/editor_controller_test.cpp")
    target_link_libraries(tinytracks_editor_controller_tests PRIVATE tinytracks_core tinytracks_test_support)
    tinytracks_configure_target(tinytracks_editor_controller_tests)
    add_test(NAME tinytracks_editor_controller_tests COMMAND tinytracks_editor_controller_tests
        "${PROJECT_SOURCE_DIR}/assets/rail_catalog.json")

    add_executable(tinytracks_render_logic_tests
        "${PROJECT_SOURCE_DIR}/tests/unit/toy_render_logic_test.cpp")
    target_link_libraries(tinytracks_render_logic_tests PRIVATE tinytracks_render_logic)
    tinytracks_configure_target(tinytracks_render_logic_tests)
    add_test(NAME tinytracks_render_logic_tests COMMAND tinytracks_render_logic_tests
        "${PROJECT_SOURCE_DIR}/assets/models")

    # Les variantes GLSL ES 3.00 doivent rester générées depuis les shaders GLSL 330.
    add_test(NAME tinytracks_shader_variants COMMAND "${Python3_EXECUTABLE}"
        "${PROJECT_SOURCE_DIR}/tools/make_es_shaders.py" --check)

    add_executable(tinytracks_train_tests "${PROJECT_SOURCE_DIR}/tests/unit/train_test.cpp")
    target_link_libraries(tinytracks_train_tests PRIVATE tinytracks_core)
    tinytracks_configure_target(tinytracks_train_tests)
    add_test(NAME tinytracks_train_tests COMMAND tinytracks_train_tests
        "${PROJECT_SOURCE_DIR}/assets/rail_catalog.json")

    # Matériel roulant (N3) : pose, attelage, dételage, manœuvres, flotte et train actif.
    add_executable(tinytracks_rolling_stock_tests
        "${PROJECT_SOURCE_DIR}/tests/unit/rolling_stock_test.cpp")
    target_link_libraries(tinytracks_rolling_stock_tests PRIVATE tinytracks_core)
    tinytracks_configure_target(tinytracks_rolling_stock_tests)
    add_test(NAME tinytracks_rolling_stock_tests COMMAND tinytracks_rolling_stock_tests
        "${PROJECT_SOURCE_DIR}/assets/rail_catalog.json")

    # Relief (P6.C) : dénivelé du catalogue, échantillonnage 3D, train en pente, aimantation par
    # altitude, superposition entre niveaux et occupation sous un pont.
    add_executable(tinytracks_relief_tests "${PROJECT_SOURCE_DIR}/tests/unit/relief_test.cpp")
    target_link_libraries(tinytracks_relief_tests PRIVATE tinytracks_core)
    tinytracks_configure_target(tinytracks_relief_tests)
    add_test(NAME tinytracks_relief_tests COMMAND tinytracks_relief_tests
        "${PROJECT_SOURCE_DIR}/assets/rail_catalog.json")

    # Rampe (P6.D) : pièce du catalogue, sens choisi à l'aimantation, enchaînement jusqu'à un
    # étage, refus sous le plateau, train sur le circuit des rampes et picking en hauteur.
    add_executable(tinytracks_ramp_tests "${PROJECT_SOURCE_DIR}/tests/unit/ramp_test.cpp")
    target_link_libraries(tinytracks_ramp_tests PRIVATE tinytracks_core)
    tinytracks_configure_target(tinytracks_ramp_tests)
    add_test(NAME tinytracks_ramp_tests COMMAND tinytracks_ramp_tests
        "${PROJECT_SOURCE_DIR}/assets/rail_catalog.json")

    # Supports automatiques (P6.E) : composition des piles, un support par raccord en hauteur,
    # filtre du pont et refus des conflits avec les voies inférieures.
    add_executable(tinytracks_supports_tests "${PROJECT_SOURCE_DIR}/tests/unit/supports_test.cpp")
    target_link_libraries(tinytracks_supports_tests PRIVATE tinytracks_core)
    tinytracks_configure_target(tinytracks_supports_tests)
    add_test(NAME tinytracks_supports_tests COMMAND tinytracks_supports_tests
        "${PROJECT_SOURCE_DIR}/assets/rail_catalog.json")

    # Pont modulaire (P6.F) : éligibilité, portées et ports d'about, panneaux du treillis, piles,
    # collisions, superposition au-dessus d'un pont, commande pont ou viaduc, déplacement,
    # collage, suppression et circuit de recette.
    add_executable(tinytracks_bridge_tests "${PROJECT_SOURCE_DIR}/tests/unit/bridge_test.cpp")
    target_link_libraries(tinytracks_bridge_tests PRIVATE tinytracks_core)
    tinytracks_configure_target(tinytracks_bridge_tests)
    add_test(NAME tinytracks_bridge_tests COMMAND tinytracks_bridge_tests
        "${PROJECT_SOURCE_DIR}/assets/rail_catalog.json")

    # Sapin de Noël (P8.A1) : décor posable, ampoules, boîtier, effets et enregistrement.
    add_executable(tinytracks_decor_tests "${PROJECT_SOURCE_DIR}/tests/unit/decor_test.cpp")
    target_link_libraries(tinytracks_decor_tests PRIVATE tinytracks_core)
    tinytracks_configure_target(tinytracks_decor_tests)
    add_test(NAME tinytracks_decor_tests COMMAND tinytracks_decor_tests
        "${PROJECT_SOURCE_DIR}/assets/rail_catalog.json")

    # Routes (P8.A2) : catalogue, raccords entre routes seulement, au sol, feux tricolores.
    add_executable(tinytracks_road_tests "${PROJECT_SOURCE_DIR}/tests/unit/road_test.cpp")
    target_link_libraries(tinytracks_road_tests PRIVATE tinytracks_core)
    tinytracks_configure_target(tinytracks_road_tests)
    add_test(NAME tinytracks_road_tests COMMAND tinytracks_road_tests
        "${PROJECT_SOURCE_DIR}/assets/rail_catalog.json")

    # Voitures (P8.A3) : graphe des trajets, conduite, feux, stop, cédez, barrières, trafic.
    add_executable(tinytracks_traffic_tests "${PROJECT_SOURCE_DIR}/tests/unit/traffic_test.cpp")
    target_link_libraries(tinytracks_traffic_tests PRIVATE tinytracks_core)
    tinytracks_configure_target(tinytracks_traffic_tests)
    add_test(NAME tinytracks_traffic_tests COMMAND tinytracks_traffic_tests
        "${PROJECT_SOURCE_DIR}/assets/rail_catalog.json")

    # Écran de chargement : avancement lissé, durée minimale, rond, train, vapeur, fondu.
    add_executable(tinytracks_loading_screen_tests "${PROJECT_SOURCE_DIR}/tests/unit/loading_screen_test.cpp")
    target_link_libraries(tinytracks_loading_screen_tests PRIVATE tinytracks_render_logic)
    tinytracks_configure_target(tinytracks_loading_screen_tests)
    add_test(NAME tinytracks_loading_screen_tests COMMAND tinytracks_loading_screen_tests)

    # Chargement fluide : file de tâches par tranches, budget, intervalles, GLB, préchargement.
    add_executable(tinytracks_loading_jobs_tests "${PROJECT_SOURCE_DIR}/tests/unit/loading_jobs_test.cpp")
    target_link_libraries(tinytracks_loading_jobs_tests PRIVATE tinytracks_render_logic)
    tinytracks_configure_target(tinytracks_loading_jobs_tests)
    add_test(NAME tinytracks_loading_jobs_tests COMMAND tinytracks_loading_jobs_tests
        "${PROJECT_SOURCE_DIR}/assets/models")

    # Météo (P8.B4) : pluie et neige, épisodes à graine fixe, voile, particules, prudence.
    add_executable(tinytracks_weather_tests "${PROJECT_SOURCE_DIR}/tests/unit/weather_test.cpp")
    target_link_libraries(tinytracks_weather_tests PRIVATE tinytracks_core tinytracks_render_logic)
    tinytracks_configure_target(tinytracks_weather_tests)
    add_test(NAME tinytracks_weather_tests COMMAND tinytracks_weather_tests)

    # Fichier de circuit (P7.A) : écriture, lecture stricte, refus typés et restauration.
    add_executable(tinytracks_circuit_file_tests "${PROJECT_SOURCE_DIR}/tests/unit/circuit_file_test.cpp")
    target_link_libraries(tinytracks_circuit_file_tests PRIVATE tinytracks_core)
    tinytracks_configure_target(tinytracks_circuit_file_tests)
    add_test(NAME tinytracks_circuit_file_tests COMMAND tinytracks_circuit_file_tests
        "${PROJECT_SOURCE_DIR}/assets/rail_catalog.json")

    # Arbres (N4) : essences, variété tirée de la graine et graines sauvegardées.
    add_executable(tinytracks_tree_tests "${PROJECT_SOURCE_DIR}/tests/unit/tree_test.cpp")
    target_link_libraries(tinytracks_tree_tests PRIVATE tinytracks_core)
    tinytracks_configure_target(tinytracks_tree_tests)
    add_test(NAME tinytracks_tree_tests COMMAND tinytracks_tree_tests
        "${PROJECT_SOURCE_DIR}/assets/rail_catalog.json")

    # Aiguillages (P6.A) : bascule, refus, talonnage, routage, conservation de l'état et levier.
    add_executable(tinytracks_turnout_tests "${PROJECT_SOURCE_DIR}/tests/unit/turnout_test.cpp")
    target_link_libraries(tinytracks_turnout_tests PRIVATE tinytracks_core)
    tinytracks_configure_target(tinytracks_turnout_tests)
    add_test(NAME tinytracks_turnout_tests COMMAND tinytracks_turnout_tests
        "${PROJECT_SOURCE_DIR}/assets/rail_catalog.json")

    # Famille des aiguillages (N5) et pièces complexes (N6) : chaque aiguillage et croisement du
    # catalogue, prolongement par les courbes du même rayon, passage d'un train sur chaque route,
    # tour du levier ; deux tests (n5, n6) pour rester sous le délai de CTest en Debug.
    add_executable(tinytracks_turnout_family_tests
        "${PROJECT_SOURCE_DIR}/tests/unit/turnout_family_test.cpp")
    target_link_libraries(tinytracks_turnout_family_tests PRIVATE tinytracks_core)
    tinytracks_configure_target(tinytracks_turnout_family_tests)
    add_test(NAME tinytracks_turnout_family_tests COMMAND tinytracks_turnout_family_tests
        "${PROJECT_SOURCE_DIR}/assets/rail_catalog.json" n5)
    add_test(NAME tinytracks_network_pieces_tests COMMAND tinytracks_turnout_family_tests
        "${PROJECT_SOURCE_DIR}/assets/rail_catalog.json" n6)
    find_program(TINYTRACKS_NODE_EXECUTABLE NAMES node nodejs)
    if(TINYTRACKS_NODE_EXECUTABLE)
        add_test(NAME tinytracks_web_storage_protocol COMMAND "${TINYTRACKS_NODE_EXECUTABLE}"
            "${PROJECT_SOURCE_DIR}/tools/test_web_storage.js")
    endif()
endif()

if(TINYTRACKS_BUILD_APP)
    include("${PROJECT_SOURCE_DIR}/cmake/raylib_prebuilt.cmake")
    if(NOT TINYTRACKS_RAYLIB_PREBUILT_DIR)
        enable_language(C)
        find_package(Git REQUIRED)
        set(TINYTRACKS_RAYLIB_COMMIT dbc56a87da87d973a9c5baa4e7438a9d20121d28)
        set(BUILD_EXAMPLES OFF CACHE BOOL "Exemples Raylib" FORCE)
        set(BUILD_SHARED_LIBS OFF CACHE BOOL "Bibliothèques statiques" FORCE)
        if(ANDROID)
            set(PLATFORM Android)
            set(GRAPHICS GRAPHICS_API_OPENGL_ES3)
            set(raylibPatchCommand
                "${CMAKE_COMMAND}"
                "-DGIT_EXECUTABLE=${GIT_EXECUTABLE}"
                "-DPATCH_FILE=${PROJECT_SOURCE_DIR}/platforms/android/raylib_es3.patch"
                "-DSOURCE_DIR=<SOURCE_DIR>"
                -P "${PROJECT_SOURCE_DIR}/cmake/apply_raylib_patch.cmake"
            )
        elseif(EMSCRIPTEN)
            set(PLATFORM Web)
            set(GRAPHICS GRAPHICS_API_OPENGL_ES3)
            set(raylibPatchCommand "")
        else()
            set(PLATFORM Desktop)
            set(GRAPHICS GRAPHICS_API_OPENGL_33)
            if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
                set(GLFW_BUILD_X11 ON CACHE BOOL "Backend X11 validé en P0" FORCE)
                set(GLFW_BUILD_WAYLAND OFF CACHE BOOL "Backend non recetté en P0" FORCE)
            endif()
            set(raylibPatchCommand "")
        endif()
        FetchContent_Declare(tinytracks_raylib
            GIT_REPOSITORY https://github.com/raysan5/raylib.git
            GIT_TAG ${TINYTRACKS_RAYLIB_COMMIT}
            UPDATE_DISCONNECTED TRUE
            PATCH_COMMAND ${raylibPatchCommand}
        )
        # Un override local FetchContent doit être le même commit, corrigé sur Android.
        if(FETCHCONTENT_SOURCE_DIR_TINYTRACKS_RAYLIB)
            execute_process(
                COMMAND "${GIT_EXECUTABLE}" rev-parse HEAD
                WORKING_DIRECTORY "${FETCHCONTENT_SOURCE_DIR_TINYTRACKS_RAYLIB}"
                RESULT_VARIABLE raylibHeadResult
                OUTPUT_VARIABLE raylibHead
                OUTPUT_STRIP_TRAILING_WHITESPACE
            )
            if(NOT raylibHeadResult EQUAL 0 OR NOT raylibHead STREQUAL TINYTRACKS_RAYLIB_COMMIT)
                message(FATAL_ERROR "Le checkout local de Raylib doit être au commit ${TINYTRACKS_RAYLIB_COMMIT}.")
            endif()
            if(ANDROID)
                execute_process(
                    COMMAND "${GIT_EXECUTABLE}" apply --ignore-space-change --reverse --check
                        "${PROJECT_SOURCE_DIR}/platforms/android/raylib_es3.patch"
                    WORKING_DIRECTORY "${FETCHCONTENT_SOURCE_DIR_TINYTRACKS_RAYLIB}"
                    RESULT_VARIABLE raylibPatchResult
                )
                if(NOT raylibPatchResult EQUAL 0)
                    message(FATAL_ERROR "Appliquer le correctif ES3 au checkout Android local avant la configuration.")
                endif()
            endif()
        endif()
        FetchContent_MakeAvailable(tinytracks_raylib)
    endif()
    # En-têtes tiers (raylib.h, raymath.h, rlgl.h) : leurs avertissements, relevés par Clang et
    # GCC en -Wextra, ne concernent pas le projet.
    get_target_property(raylibIncludes raylib INTERFACE_INCLUDE_DIRECTORIES)
    if(raylibIncludes)
        set_property(TARGET raylib APPEND PROPERTY INTERFACE_SYSTEM_INCLUDE_DIRECTORIES
            "${raylibIncludes}")
    endif()

    add_library(tinytracks_render STATIC
        "${PROJECT_SOURCE_DIR}/src/rendering/asset_files.cpp"
        "${PROJECT_SOURCE_DIR}/src/rendering/backend_info.cpp"
        "${PROJECT_SOURCE_DIR}/src/rendering/draw_effects.cpp"
        "${PROJECT_SOURCE_DIR}/src/rendering/draw_interface.cpp"
        "${PROJECT_SOURCE_DIR}/src/rendering/draw_world.cpp"
        "${PROJECT_SOURCE_DIR}/src/rendering/gl_extensions.cpp"
        "${PROJECT_SOURCE_DIR}/src/rendering/raylib_renderer.cpp"
        "${PROJECT_SOURCE_DIR}/src/rendering/raylib_model.cpp"
        "${PROJECT_SOURCE_DIR}/src/rendering/toy_pipeline.cpp"
        "${PROJECT_SOURCE_DIR}/src/rendering/turnout_animator.cpp")
    target_include_directories(tinytracks_render PUBLIC "${PROJECT_SOURCE_DIR}/src")
    target_link_libraries(tinytracks_render PUBLIC tinytracks_render_logic tinytracks_core)
    target_link_libraries(tinytracks_render PRIVATE raylib nlohmann_json::nlohmann_json)
    if(ANDROID)
        # Lecture des assets de l'APK par l'AAssetManager (asset_files.cpp, N7.3).
        target_include_directories(tinytracks_render PRIVATE
            "${CMAKE_ANDROID_NDK}/sources/android/native_app_glue")
        target_link_libraries(tinytracks_render PRIVATE android)
    endif()
    if(WIN32)
        target_link_libraries(tinytracks_render PRIVATE winmm)
    endif()
    set_target_properties(tinytracks_render PROPERTIES POSITION_INDEPENDENT_CODE ON)
    tinytracks_configure_target(tinytracks_render)

    add_library(tinytracks_app STATIC
        "${PROJECT_SOURCE_DIR}/src/app/application.cpp"
        "${PROJECT_SOURCE_DIR}/src/platform/common/host_services.cpp"
        "${PROJECT_SOURCE_DIR}/src/platform/desktop/key_glyphs.cpp"
        "${PROJECT_SOURCE_DIR}/src/platform/desktop/window_icon.cpp")
    target_include_directories(tinytracks_app PUBLIC "${PROJECT_SOURCE_DIR}/src")
    target_link_libraries(tinytracks_app PRIVATE tinytracks_session tinytracks_render raylib)
    if(ANDROID)
        target_include_directories(tinytracks_app PRIVATE
            "${CMAKE_ANDROID_NDK}/sources/android/native_app_glue")
        target_link_libraries(tinytracks_app PRIVATE android)
    endif()
    set_target_properties(tinytracks_app PROPERTIES POSITION_INDEPENDENT_CODE ON)
    tinytracks_configure_target(tinytracks_app)

    if(ANDROID)
        add_library(tinytracks SHARED "${PROJECT_SOURCE_DIR}/src/main.cpp")
        target_link_options(tinytracks PRIVATE -u ANativeActivity_onCreate)
    else()
        add_executable(tinytracks "${PROJECT_SOURCE_DIR}/src/main.cpp")
        # Windows : application fenêtrée sans console ; main() reste le point d'entrée. Les
        # sorties standard restent redirigeables (fichier, tube) pour le diagnostic.
        if(WIN32)
            if(MSVC)
                target_link_options(tinytracks PRIVATE "/SUBSYSTEM:WINDOWS" "/ENTRY:mainCRTStartup")
            else()
                target_link_options(tinytracks PRIVATE "-mwindows")
            endif()
            # Icône de l'exécutable et de la classe de fenêtre (art/branding/make_branding.py).
            enable_language(RC)
            target_sources(tinytracks PRIVATE "${PROJECT_SOURCE_DIR}/platforms/windows/tinytracks.rc")
            set_property(SOURCE "${PROJECT_SOURCE_DIR}/platforms/windows/tinytracks.rc"
                APPEND PROPERTY OBJECT_DEPENDS "${PROJECT_SOURCE_DIR}/platforms/windows/tinytracks.ico")
        endif()
        if(EMSCRIPTEN)
            set_target_properties(tinytracks PROPERTIES SUFFIX ".html")
            set(webShell "${PROJECT_SOURCE_DIR}/platforms/web/game_shell.html")
            set_property(TARGET tinytracks APPEND PROPERTY LINK_DEPENDS "${webShell}")
            target_link_options(tinytracks PRIVATE "SHELL:--shell-file \"${webShell}\"")
        endif()
    endif()
    if(ANDROID)
        # Raylib ES3 appelle glVertexAttribDivisor, exporté uniquement par libGLESv3.
        target_link_libraries(tinytracks PRIVATE GLESv3)
    endif()
    # Les GLB sont versionnés dans assets/models et distribués tels quels avec assets/ sur toutes
    # les plateformes. Windows est la plateforme de référence de leur génération (décision du
    # propriétaire du 4 décembre 2026) : les générateurs de art/ y sont rejoués dans le dossier de
    # build uniquement pour vérifier que les fichiers versionnés correspondent toujours octet pour
    # octet à leurs sources. Sous Linux, les bibliothèques mathématiques donnent des écarts au
    # dernier chiffre et un autre ordre de sommets : le contrôle y est désactivé par défaut.
    # Prototype P0.08 : contrôle de reproductibilité des GLB Pastel et Twilight.
    if(WIN32 AND NOT CMAKE_CROSSCOMPILING)
        option(TINYTRACKS_P008_ASSETS "Vérifier les GLB P0.08 contre une génération fraîche" ON)
    else()
        option(TINYTRACKS_P008_ASSETS "Vérifier les GLB P0.08 contre une génération fraîche" OFF)
    endif()
    if(TINYTRACKS_P008_ASSETS)
        execute_process(
            COMMAND "${Python3_EXECUTABLE}" -c "import numpy; import scipy; import trimesh"
            RESULT_VARIABLE tinytracksP008Dependencies
        )
        if(NOT tinytracksP008Dependencies EQUAL 0)
            message(FATAL_ERROR
                "Modèles P0.08 : installer les versions épinglées de tools/requirements-assets.txt.")
        endif()
        set(tinytracksP008Output "${CMAKE_CURRENT_BINARY_DIR}/generated/p008")
        add_custom_command(
            OUTPUT "${tinytracksP008Output}/pastel.glb" "${tinytracksP008Output}/twilight.glb"
            COMMAND "${CMAKE_COMMAND}" -E make_directory "${tinytracksP008Output}"
            COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/art/prototypes/p008/prototype.py"
                "${tinytracksP008Output}" --glb-only
            DEPENDS "${PROJECT_SOURCE_DIR}/art/prototypes/p008/prototype.py"
            COMMENT "Génération reproductible des modèles GLB Pastel et Twilight (sans VTK)"
            VERBATIM)
        add_custom_target(tinytracks_p008_assets ALL
            DEPENDS "${tinytracksP008Output}/pastel.glb" "${tinytracksP008Output}/twilight.glb")
    endif()
    # Petit catalogue P2.B : contrôle de reproductibilité des GLB V4 depuis le catalogue partagé.
    if(WIN32 AND NOT CMAKE_CROSSCOMPILING)
        option(TINYTRACKS_RAIL_ASSETS "Vérifier les GLB ferroviaires V4 contre une génération fraîche" ON)
    else()
        option(TINYTRACKS_RAIL_ASSETS "Vérifier les GLB ferroviaires V4 contre une génération fraîche" OFF)
    endif()
    if(TINYTRACKS_RAIL_ASSETS)
        execute_process(
            COMMAND "${Python3_EXECUTABLE}" -c "import numpy; import scipy; import shapely; import trimesh"
            RESULT_VARIABLE tinytracksRailDependencies
        )
        if(NOT tinytracksRailDependencies EQUAL 0)
            message(FATAL_ERROR
                "Modèles ferroviaires : installer les versions épinglées de tools/requirements-assets.txt.")
        endif()
        set(tinytracksRailOutput "${CMAKE_CURRENT_BINARY_DIR}/generated/rails")
        # Tous les GLB ferroviaires du catalogue : kit (generate.py), aiguillages simples
        # (animate_turnout.py), variantes N5 (turnout_kit.py) et pièces en réseau N6 avec la
        # section de dételage (network_kit.py). Un témoin marque la fin de la génération ; la
        # liste des fichiers attendus est lue dans le catalogue par test_rail_models.py.
        set(tinytracksRailStamp "${tinytracksRailOutput}/generated.stamp")
        add_custom_command(
            OUTPUT "${tinytracksRailStamp}"
            COMMAND "${CMAKE_COMMAND}" -E make_directory "${tinytracksRailOutput}"
            COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/art/prototypes/p203/generate.py"
                "${tinytracksRailOutput}" --catalog "${TINYTRACKS_RAIL_CATALOG}" --no-render
            COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/art/prototypes/p203/animate_turnout.py"
                "${tinytracksRailOutput}" --catalog "${TINYTRACKS_RAIL_CATALOG}"
            COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/art/prototypes/p203/turnout_kit.py"
                "${tinytracksRailOutput}" --catalog "${TINYTRACKS_RAIL_CATALOG}"
            COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/art/prototypes/p203/network_kit.py"
                "${tinytracksRailOutput}" --catalog "${TINYTRACKS_RAIL_CATALOG}"
            COMMAND "${CMAKE_COMMAND}" -E touch "${tinytracksRailStamp}"
            DEPENDS "${TINYTRACKS_RAIL_CATALOG}"
                "${PROJECT_SOURCE_DIR}/art/prototypes/p203/generate.py"
                "${PROJECT_SOURCE_DIR}/art/prototypes/p203/animate_turnout.py"
                "${PROJECT_SOURCE_DIR}/art/prototypes/p203/turnout_kit.py"
                "${PROJECT_SOURCE_DIR}/art/prototypes/p203/network_kit.py"
                "${PROJECT_SOURCE_DIR}/art/prototypes/p203/catalog_source.py"
                "${TINYTRACKS_RAIL_VALIDATOR}"
            COMMENT "Génération reproductible des GLB du kit ferroviaire, des aiguillages et des pièces N6"
            VERBATIM)
        add_custom_target(tinytracks_rail_assets ALL DEPENDS "${tinytracksRailStamp}")
    endif()
    file(GLOB_RECURSE tinytracksAssets CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/assets/*")
    if(EMSCRIPTEN)
        set(storageJs "${PROJECT_SOURCE_DIR}/platforms/web/storage.js")
        set(storageLibrary "${PROJECT_SOURCE_DIR}/platforms/web/storage_library.js")
        set_property(TARGET tinytracks APPEND PROPERTY LINK_DEPENDS
            "${storageJs}" "${storageLibrary}" ${tinytracksAssets})
        target_link_options(tinytracks PRIVATE
            "SHELL:--pre-js \"${storageJs}\""
            "SHELL:--js-library \"${storageLibrary}\""
            "SHELL:--embed-file \"${PROJECT_SOURCE_DIR}/assets@/assets\""
            -lidbfs.js -sFORCE_FILESYSTEM=1
            # Plus de 300 modèles GLB : le tas dépasse vite la mémoire initiale (OOM constaté en
            # N7.2 sans croissance).
            -sALLOW_MEMORY_GROWTH=1
            # ENV exporté : le gabarit HTML y recopie les paramètres d'URL TINYTRACKS_*.
            -sEXPORTED_RUNTIME_METHODS=ENV)
        # Favicon, icône Apple et logo de la page d'attente, servis à côté de tinytracks.html.
        add_custom_command(TARGET tinytracks POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E copy_directory
                "${PROJECT_SOURCE_DIR}/platforms/web/branding" "$<TARGET_FILE_DIR:tinytracks>/branding"
            COMMAND "${CMAKE_COMMAND}" -E copy
                "${PROJECT_SOURCE_DIR}/assets/branding/logo_wordmark.png"
                "$<TARGET_FILE_DIR:tinytracks>/branding/logo_wordmark.png"
            VERBATIM)
    elseif(NOT ANDROID)
        set_property(TARGET tinytracks APPEND PROPERTY LINK_DEPENDS ${tinytracksAssets})
        add_custom_command(TARGET tinytracks POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E copy_directory
                "${PROJECT_SOURCE_DIR}/assets" "$<TARGET_FILE_DIR:tinytracks>/assets"
            VERBATIM)
    endif()
    target_link_libraries(tinytracks PRIVATE tinytracks_app)
    tinytracks_configure_target(tinytracks)
    if(NOT ANDROID AND NOT EMSCRIPTEN)
        add_test(NAME tinytracks_link_probe COMMAND tinytracks --verify)
        set_tests_properties(tinytracks_link_probe PROPERTIES TIMEOUT 10)
        if(TINYTRACKS_LINUX_UI_TEST)
            find_program(TINYTRACKS_XVFB_RUN_EXECUTABLE NAMES xvfb-run REQUIRED)
            execute_process(
                COMMAND "${Python3_EXECUTABLE}" -c "from PIL import Image, ImageChops; from Xlib.ext import xtest"
                RESULT_VARIABLE tinytracksUiDependencies
            )
            if(NOT tinytracksUiDependencies EQUAL 0)
                message(FATAL_ERROR "Installer les dépendances de recette UI : Pillow et python-xlib.")
            endif()
            add_test(NAME tinytracks_linux_ui
                COMMAND "${TINYTRACKS_XVFB_RUN_EXECUTABLE}" -a "${Python3_EXECUTABLE}"
                    "${PROJECT_SOURCE_DIR}/tools/test_linux_ui.py" "$<TARGET_FILE:tinytracks>"
                    "${CMAKE_CURRENT_BINARY_DIR}/fixtures/linux-ui")
            set_tests_properties(tinytracks_linux_ui PROPERTIES TIMEOUT 300 RESOURCE_LOCK tinytracks_gpu_display)
            add_test(NAME tinytracks_linux_ui_from_root
                COMMAND "${TINYTRACKS_XVFB_RUN_EXECUTABLE}" -a "${Python3_EXECUTABLE}"
                    "${PROJECT_SOURCE_DIR}/tools/test_linux_ui.py" "$<TARGET_FILE:tinytracks>"
                    "${CMAKE_CURRENT_BINARY_DIR}/fixtures/linux-ui-from-root"
                    --cwd "${PROJECT_SOURCE_DIR}"
                    --reference "${CMAKE_CURRENT_BINARY_DIR}/fixtures/linux-ui/01-closed.png")
            set_tests_properties(tinytracks_linux_ui_from_root PROPERTIES
                TIMEOUT 300 DEPENDS tinytracks_linux_ui RESOURCE_LOCK tinytracks_gpu_display)
        endif()
        if(TINYTRACKS_BUILD_TESTS AND TINYTRACKS_P008_ASSETS)
            add_test(NAME tinytracks_p008_models
                COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tools/test_p008_models.py"
                    "${tinytracksP008Output}" "$<TARGET_FILE_DIR:tinytracks>/assets/models")
            set_tests_properties(tinytracks_p008_models PROPERTIES TIMEOUT 20)
        endif()
        if(TINYTRACKS_BUILD_TESTS AND TINYTRACKS_RAIL_ASSETS)
            add_test(NAME tinytracks_rail_models
                COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tools/test_rail_models.py"
                    "${TINYTRACKS_RAIL_CATALOG}" "${tinytracksRailOutput}"
                    "$<TARGET_FILE_DIR:tinytracks>/assets/models")
            set_tests_properties(tinytracks_rail_models PROPERTIES TIMEOUT 120)
        endif()
        if(TINYTRACKS_BUILD_TESTS)
            add_executable(tinytracks_model_cache_test
                "${PROJECT_SOURCE_DIR}/tests/integration/model_cache_test.cpp")
            target_link_libraries(tinytracks_model_cache_test PRIVATE tinytracks_render raylib)
            tinytracks_configure_target(tinytracks_model_cache_test)
            set(TINYTRACKS_PROTOTYPE_DIR "" CACHE PATH
                "Autre dossier des GLB Pastel et Twilight de P0.08 (vide : assets/models)")
            set(tinytracksPrototypeDir "${TINYTRACKS_PROTOTYPE_DIR}")
            if(NOT tinytracksPrototypeDir)
                set(tinytracksPrototypeDir "${PROJECT_SOURCE_DIR}/assets/models")
            endif()
            set(tinytracksGpuTestRunner "")
            if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
                find_program(TINYTRACKS_XVFB_RUN_EXECUTABLE NAMES xvfb-run REQUIRED)
                set(tinytracksGpuTestRunner "${TINYTRACKS_XVFB_RUN_EXECUTABLE}" -a)
            endif()
            foreach(model IN ITEMS pastel twilight)
                if(NOT EXISTS "${tinytracksPrototypeDir}/${model}.glb")
                    message(FATAL_ERROR "Prototype GLB absent : ${model}.glb")
                endif()
            endforeach()
            add_test(NAME tinytracks_model_cache_test COMMAND ${tinytracksGpuTestRunner}
                "$<TARGET_FILE:tinytracks_model_cache_test>"
                "${tinytracksPrototypeDir}/pastel.glb"
                "${tinytracksPrototypeDir}/twilight.glb"
                "${CMAKE_CURRENT_BINARY_DIR}/fixtures/p008-render")
            set_tests_properties(tinytracks_model_cache_test PROPERTIES TIMEOUT 60 RESOURCE_LOCK tinytracks_gpu_display)
            # Chaîne « jouet » P5.A : shaders, ombres, MSAA et post-traitement sur un vrai contexte.
            add_executable(tinytracks_toy_render_test
                "${PROJECT_SOURCE_DIR}/tests/integration/toy_render_test.cpp")
            target_link_libraries(tinytracks_toy_render_test PRIVATE tinytracks_render raylib)
            tinytracks_configure_target(tinytracks_toy_render_test)
            add_test(NAME tinytracks_toy_render_test COMMAND ${tinytracksGpuTestRunner}
                "$<TARGET_FILE:tinytracks_toy_render_test>"
                "${PROJECT_SOURCE_DIR}/assets"
                "${CMAKE_CURRENT_BINARY_DIR}/fixtures/p5a-render")
            set_tests_properties(tinytracks_toy_render_test PROPERTIES TIMEOUT 60 RESOURCE_LOCK tinytracks_gpu_display)
            set(TINYTRACKS_TURNOUT_REFERENCE_DIR "" CACHE PATH "Dossier des deux poses de l'aiguillage droit R40")
            if(TINYTRACKS_TURNOUT_REFERENCE_DIR)
                foreach(pose IN ITEMS turnout_r40_right turnout_r40_right_diverging)
                    if(NOT EXISTS "${TINYTRACKS_TURNOUT_REFERENCE_DIR}/${pose}.glb")
                        message(FATAL_ERROR "Pose d'aiguillage absente : ${pose}.glb")
                    endif()
                endforeach()
                add_executable(tinytracks_turnout_probe
                    "${PROJECT_SOURCE_DIR}/tests/integration/turnout_probe.cpp")
                target_link_libraries(tinytracks_turnout_probe PRIVATE raylib)
                if(WIN32)
                    target_link_libraries(tinytracks_turnout_probe PRIVATE winmm)
                endif()
                tinytracks_configure_target(tinytracks_turnout_probe)
                add_test(NAME tinytracks_turnout_probe COMMAND tinytracks_turnout_probe
                    "${TINYTRACKS_TURNOUT_REFERENCE_DIR}/turnout_r40_right.glb"
                    "${TINYTRACKS_TURNOUT_REFERENCE_DIR}/turnout_r40_right_diverging.glb"
                    "${CMAKE_CURRENT_BINARY_DIR}/fixtures/turnout-animation")
                set_tests_properties(tinytracks_turnout_probe PROPERTIES TIMEOUT 60 RESOURCE_LOCK tinytracks_gpu_display)
            endif()
        endif()
    endif()
endif()
