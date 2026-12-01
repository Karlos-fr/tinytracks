# @file rail_catalog.cmake
# @brief Contrôle le contrat des définitions ferroviaires avant toute compilation.

set(TINYTRACKS_RAIL_CATALOG "${PROJECT_SOURCE_DIR}/assets/rail_catalog.json")
set(TINYTRACKS_RAIL_VALIDATOR "${PROJECT_SOURCE_DIR}/tools/validate_rail_catalog.py")
add_custom_target(check_rail_catalog ALL
    COMMAND "${Python3_EXECUTABLE}" "${TINYTRACKS_RAIL_VALIDATOR}" "${TINYTRACKS_RAIL_CATALOG}"
    COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tools/test_rail_catalog.py"
    DEPENDS "${TINYTRACKS_RAIL_CATALOG}" "${TINYTRACKS_RAIL_VALIDATOR}"
            "${PROJECT_SOURCE_DIR}/tools/test_rail_catalog.py"
    VERBATIM)
add_test(NAME rail_catalog_validation
    COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tools/test_rail_catalog.py")
