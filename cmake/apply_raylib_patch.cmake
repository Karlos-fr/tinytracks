# @file apply_raylib_patch.cmake
# @brief Applique le correctif Android ES3 à une copie FetchContent de Raylib.

execute_process(
    COMMAND "${GIT_EXECUTABLE}" apply --ignore-space-change --reverse --check "${PATCH_FILE}"
    WORKING_DIRECTORY "${SOURCE_DIR}"
    RESULT_VARIABLE alreadyApplied
    OUTPUT_QUIET ERROR_QUIET
)
if(alreadyApplied EQUAL 0)
    return()
endif()
execute_process(
    COMMAND "${GIT_EXECUTABLE}" apply --ignore-space-change "${PATCH_FILE}"
    WORKING_DIRECTORY "${SOURCE_DIR}"
    RESULT_VARIABLE patchResult
)
if(NOT patchResult EQUAL 0)
    message(FATAL_ERROR "Le correctif Raylib Android ES3 ne peut pas être appliqué.")
endif()
