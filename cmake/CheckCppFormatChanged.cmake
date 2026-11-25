# clang-format on exactly the working tree's changed C++ files. Companion to the
# whole-repository `dvs_format_check_cpp` target (cmake/Quality.cmake); the file list passed
# in is the same formattable set, so the two runs can never disagree about scope. A pure-QML
# or docs change therefore stops paying the ~12 s whole-repository C++ scan, and the scan
# itself drops to the changed files.
#
# Self-counting by contract, mirroring RunClangTidyChanged.cmake: the script asserts that it
# planned and executed the same number of checks and that every git invocation succeeded, so
# a silently empty or mis-parsed list cannot turn into a green pass. A legitimately empty
# selection (no changed C++ file) passes with both counts at zero and says so.

if(NOT DEFINED CLANG_FORMAT_EXECUTABLE OR NOT DEFINED BINARY_DIR OR NOT DEFINED FILE_LIST
    OR NOT DEFINED GIT_EXECUTABLE OR NOT DEFINED SOURCE_DIR)
    message(FATAL_ERROR
        "CheckCppFormatChanged.cmake requires CLANG_FORMAT_EXECUTABLE, BINARY_DIR, FILE_LIST, "
        "GIT_EXECUTABLE and SOURCE_DIR.")
endif()

file(STRINGS "${FILE_LIST}" dvs_formattable_files)
list(REMOVE_DUPLICATES dvs_formattable_files)

# git emits forward slashes on every platform; the generated file list carries absolute
# paths, so the git side is normalized against SOURCE_DIR before the membership test.
execute_process(
    COMMAND "${GIT_EXECUTABLE}" -C "${SOURCE_DIR}" diff --name-only --diff-filter=ACMR
    OUTPUT_VARIABLE dvs_diff_output
    RESULT_VARIABLE dvs_diff_result
    OUTPUT_STRIP_TRAILING_WHITESPACE
)
if(NOT dvs_diff_result EQUAL 0)
    message(FATAL_ERROR "git diff failed (exit ${dvs_diff_result}); cannot select changed files.")
endif()
execute_process(
    COMMAND "${GIT_EXECUTABLE}" -C "${SOURCE_DIR}" ls-files --others --exclude-standard
    OUTPUT_VARIABLE dvs_untracked_output
    RESULT_VARIABLE dvs_untracked_result
    OUTPUT_STRIP_TRAILING_WHITESPACE
)
if(NOT dvs_untracked_result EQUAL 0)
    message(FATAL_ERROR "git ls-files failed (exit ${dvs_untracked_result}); cannot select changed files.")
endif()

set(dvs_changed_files ${dvs_diff_output} ${dvs_untracked_output})
separate_arguments(dvs_changed_files NATIVE_COMMAND "${dvs_changed_files}")
list(REMOVE_DUPLICATES dvs_changed_files)

set(dvs_planned 0)
set(dvs_planned_list "")
foreach(dvs_changed IN LISTS dvs_changed_files)
    if(dvs_changed MATCHES "\\.(cpp|cc|cxx|h|hh|hpp|hxx)$")
        cmake_path(SET dvs_changed_abs NORMALIZE "${SOURCE_DIR}/${dvs_changed}")
        if(dvs_changed_abs IN_LIST dvs_formattable_files)
            list(APPEND dvs_planned_list "${dvs_changed_abs}")
            math(EXPR dvs_planned "${dvs_planned} + 1")
        endif()
    endif()
endforeach()

if(dvs_planned EQUAL 0)
    message(STATUS "format-check-changed: 0 changed formattable C++ files "
        "(QML-only, docs-only or non-C++ change; the full format-check stays authoritative)")
    return()
endif()

set(dvs_executed 0)
set(dvs_failed "")
foreach(dvs_file IN LISTS dvs_planned_list)
    execute_process(
        COMMAND "${CLANG_FORMAT_EXECUTABLE}" --dry-run --Werror "${dvs_file}"
        RESULT_VARIABLE dvs_format_result
        OUTPUT_QUIET
        ERROR_VARIABLE dvs_diagnostics
        ENCODING UTF-8
    )
    math(EXPR dvs_executed "${dvs_executed} + 1")
    if(NOT dvs_format_result EQUAL 0)
        list(APPEND dvs_failed "${dvs_file} (exit ${dvs_format_result})")
    endif()
endforeach()

if(NOT dvs_executed EQUAL dvs_planned)
    message(FATAL_ERROR "format-check-changed count mismatch: planned ${dvs_planned}, executed ${dvs_executed}.")
endif()
list(LENGTH dvs_failed dvs_failed_count)
if(dvs_failed_count GREATER 0)
    message(FATAL_ERROR "format-check-changed: ${dvs_failed_count}/${dvs_executed} files need formatting:\n  ${dvs_failed}")
endif()
message(STATUS "format-check-changed: ${dvs_executed}/${dvs_planned} files clean "
    "(counts asserted; full format-check remains the hand-off gate)")
