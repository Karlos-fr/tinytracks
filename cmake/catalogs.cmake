# @file catalogs.cmake
# @brief Vérifie les catalogues et génère les données intégrées à chaque build.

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
