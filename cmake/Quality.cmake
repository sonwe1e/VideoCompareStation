include_guard(GLOBAL)

function(_dvs_add_missing_tool_target target toolName)
    add_custom_target(
        "${target}"
        COMMAND "${CMAKE_COMMAND}" -E echo "${toolName} is required for target ${target}."
        COMMAND "${CMAKE_COMMAND}" -E false
        VERBATIM
    )
endfunction()

function(_dvs_require_llvm_tool_version executable toolName)
    set(dvs_required_llvm_tool_version "19.1.5")
    execute_process(
        COMMAND "${executable}" --version
        RESULT_VARIABLE dvs_tool_version_result
        OUTPUT_VARIABLE dvs_tool_version_output
        ERROR_VARIABLE dvs_tool_version_error
        OUTPUT_STRIP_TRAILING_WHITESPACE
        ERROR_STRIP_TRAILING_WHITESPACE
    )
    if(NOT dvs_tool_version_result EQUAL 0)
        message(FATAL_ERROR
            "Could not determine ${toolName} version from '${executable}': ${dvs_tool_version_error}")
    endif()

    string(REGEX MATCH "[0-9]+\\.[0-9]+\\.[0-9]+" dvs_tool_version "${dvs_tool_version_output}")
    if(NOT dvs_tool_version)
        message(FATAL_ERROR
            "Could not parse the ${toolName} version from '${dvs_tool_version_output}'.")
    endif()

    if(NOT "${dvs_tool_version}" STREQUAL "${dvs_required_llvm_tool_version}")
        message(FATAL_ERROR
            "CompareStation requires ${toolName} ${dvs_required_llvm_tool_version}, but '${executable}' "
            "reports ${dvs_tool_version}.")
    endif()
endfunction()

function(dvs_add_quality_targets)
    add_custom_target(
        dvs_check_no_playback_qimage
        COMMAND
            "${CMAKE_COMMAND}"
            "-DPROJECT_SOURCE_DIR=${PROJECT_SOURCE_DIR}"
            -P
            "${PROJECT_SOURCE_DIR}/cmake/CheckNoPlaybackQImage.cmake"
        VERBATIM
    )

    set(dvs_quality_tool_hints)
    # Hosted CI provisions the exact LLVM release outside Visual Studio. Prefer that
    # directory to the image's bundled LLVM; version checks below remain mandatory.
    if(NOT "$ENV{DVS_LLVM_BIN}" STREQUAL "")
        if(NOT IS_DIRECTORY "$ENV{DVS_LLVM_BIN}")
            message(FATAL_ERROR "DVS_LLVM_BIN must name an existing LLVM bin directory.")
        endif()
        list(APPEND dvs_quality_tool_hints "$ENV{DVS_LLVM_BIN}")
    endif()
    if(NOT "$ENV{VCINSTALLDIR}" STREQUAL "")
        file(TO_CMAKE_PATH "$ENV{VCINSTALLDIR}" dvs_vc_install_dir)
        cmake_path(APPEND dvs_vc_install_dir "Tools/Llvm/x64/bin"
                   OUTPUT_VARIABLE dvs_vc_llvm_bin_dir)
        list(APPEND dvs_quality_tool_hints "${dvs_vc_llvm_bin_dir}")
    endif()
    if(NOT "$ENV{VCToolsInstallDir}" STREQUAL "")
        file(TO_CMAKE_PATH "$ENV{VCToolsInstallDir}" dvs_vc_tools_install_dir)
        # vcvarsall includes a trailing separator; strip it before walking up from the version.
        string(REGEX REPLACE "/+$" "" dvs_vc_tools_install_dir "${dvs_vc_tools_install_dir}")
        cmake_path(GET dvs_vc_tools_install_dir PARENT_PATH dvs_msvc_tools_dir)
        cmake_path(GET dvs_msvc_tools_dir PARENT_PATH dvs_vc_tools_dir)
        list(APPEND dvs_quality_tool_hints "${dvs_vc_tools_dir}/Llvm/x64/bin")
    endif()

    file(
        GLOB_RECURSE cppFormatFiles
        CONFIGURE_DEPENDS
        "${PROJECT_SOURCE_DIR}/src/*.cpp"
        "${PROJECT_SOURCE_DIR}/src/*.h"
        "${PROJECT_SOURCE_DIR}/tests/*.cpp"
        "${PROJECT_SOURCE_DIR}/tests/*.h"
    )
    # Vendored third-party sources keep their upstream layout; they are excluded from the
    # formatting gate just like they are from clang-tidy's header filter.
    list(FILTER cppFormatFiles EXCLUDE REGEX "[/\\\\](third_party|onnxruntime)[/\\\\]")
    file(
        GLOB_RECURSE cppLintFiles
        CONFIGURE_DEPENDS
        "${PROJECT_SOURCE_DIR}/src/*.cpp"
    )
    # clang-tidy's MSVC frontend does not reliably parse the Windows SDK headers used by the
    # platform adapter. Production adapters outside that boundary retain analyzer coverage;
    # platform code and all tests remain warning-fatal under the MSVC /W4 /WX build gate.
    list(FILTER cppLintFiles EXCLUDE REGEX "[/\\\\]platform_windows[/\\\\]")
    if(DVS_BUILD_UI)
        file(
            GLOB_RECURSE qmlFiles
            CONFIGURE_DEPENDS
            "${PROJECT_SOURCE_DIR}/src/ui_qml/qml/*.qml"
        )
    endif()
    list(SORT cppFormatFiles)
    list(SORT cppLintFiles)
    list(SORT qmlFiles)

    find_program(
        CLANG_FORMAT_EXECUTABLE
        NAMES clang-format
        HINTS ${dvs_quality_tool_hints}
        REQUIRED
    )
    find_program(
        CLANG_TIDY_EXECUTABLE
        NAMES clang-tidy
        HINTS ${dvs_quality_tool_hints}
        REQUIRED
    )
    _dvs_require_llvm_tool_version("${CLANG_FORMAT_EXECUTABLE}" "clang-format")
    _dvs_require_llvm_tool_version("${CLANG_TIDY_EXECUTABLE}" "clang-tidy")

    # The file list goes through a generated file instead of the command line: one argument per
    # source pushes a single CreateProcess call past the Windows 32,767-character limit on any
    # deep checkout (see the PR #36 build-path record), which failed format-check with "The
    # system cannot execute the specified program". The script loops per file, so the command
    # line stays constant no matter where the repository lives.
    set(cppFormatFileList "${CMAKE_BINARY_DIR}/dvs-cpp-format-files.txt")
    string(REPLACE ";" "\n" cppFormatFileListContents "${cppFormatFiles}")
    file(GENERATE OUTPUT "${cppFormatFileList}" CONTENT "${cppFormatFileListContents}\n")

    add_custom_target(
        dvs_format_cpp
        COMMAND
            "${CMAKE_COMMAND}"
            "-DCLANG_FORMAT_EXECUTABLE=${CLANG_FORMAT_EXECUTABLE}"
            "-DFILE_LIST=${cppFormatFileList}"
            -DDVS_FORMAT_APPLY=ON
            -P "${PROJECT_SOURCE_DIR}/cmake/CheckCppFormat.cmake"
        VERBATIM
    )
    add_custom_target(
        dvs_format_check_cpp
        COMMAND
            "${CMAKE_COMMAND}"
            "-DCLANG_FORMAT_EXECUTABLE=${CLANG_FORMAT_EXECUTABLE}"
            "-DFILE_LIST=${cppFormatFileList}"
            -P "${PROJECT_SOURCE_DIR}/cmake/CheckCppFormat.cmake"
        VERBATIM
    )
    # clang-tidy is designed to analyze one translation unit per process. Passing the complete
    # source list to one LLVM 19.1.5 process can retain analyzer state across translation units
    # and crash inside the MSVC standard-library model, hiding the actual lint result.
    add_custom_target(lint)
    add_custom_target(dvs_lint_prerequisites)
    set(dvs_lint_unit_count 0)
    foreach(dvs_cpp_lint_file IN LISTS cppLintFiles)
        math(EXPR dvs_lint_unit_count "${dvs_lint_unit_count} + 1")
        set(dvs_lint_target "dvs_lint_tu_${dvs_lint_unit_count}")
        file(RELATIVE_PATH dvs_lint_relative_path "${PROJECT_SOURCE_DIR}" "${dvs_cpp_lint_file}")
        add_custom_target(
            ${dvs_lint_target}
            COMMAND "${CLANG_TIDY_EXECUTABLE}" "-p=${CMAKE_BINARY_DIR}"
                "--extra-arg=-Wno-unused-command-line-argument" "${dvs_cpp_lint_file}"
            COMMENT "clang-tidy ${dvs_lint_relative_path}"
            JOB_POOL dvs_background
            VERBATIM
        )
        add_dependencies(${dvs_lint_target} dvs_lint_prerequisites)
        add_dependencies(lint ${dvs_lint_target})
    endforeach()

    # Targeted lint for the development loop: lint-changed re-runs clang-tidy on exactly
    # the lintable C++ files touched by the working tree (modified plus untracked), so an
    # iteration pays seconds instead of the whole-repository pass. The full `lint` target
    # remains the hand-off gate; a header-only change legitimately selects zero files.
    set(cppLintFileList "${CMAKE_BINARY_DIR}/dvs-cpp-lint-files.txt")
    string(REPLACE ";" "\n" cppLintFileListContents "${cppLintFiles}")
    file(GENERATE OUTPUT "${cppLintFileList}" CONTENT "${cppLintFileListContents}\n")
    find_package(Git REQUIRED)
    add_custom_target(
        lint-changed
        COMMAND
            "${CMAKE_COMMAND}"
            "-DCLANG_TIDY_EXECUTABLE=${CLANG_TIDY_EXECUTABLE}"
            "-DBINARY_DIR=${CMAKE_BINARY_DIR}"
            "-DFILE_LIST=${cppLintFileList}"
            "-DGIT_EXECUTABLE=${GIT_EXECUTABLE}"
            "-DSOURCE_DIR=${PROJECT_SOURCE_DIR}"
            -P "${PROJECT_SOURCE_DIR}/cmake/RunClangTidyChanged.cmake"
        VERBATIM
    )
    # No dvs_check_msvc_dependencies dependency here: the wrapper runs exactly one header
    # dependency pass per invocation (BP-13), so a wrapper-driven lint-changed would pay it
    # twice. The standalone `lint`/`format-check` entries keep their own dependency.

    # Targeted format check for the development loop (BP-04): format-check-changed runs
    # clang-format on exactly the formattable C++ files touched by the working tree
    # (modified plus untracked), so a QML-only or docs-only iteration stops paying the
    # whole-repository scan. The full dvs_format_check_cpp stays the hand-off gate.
    add_custom_target(
        format-check-changed
        COMMAND
            "${CMAKE_COMMAND}"
            "-DCLANG_FORMAT_EXECUTABLE=${CLANG_FORMAT_EXECUTABLE}"
            "-DBINARY_DIR=${CMAKE_BINARY_DIR}"
            "-DFILE_LIST=${cppFormatFileList}"
            "-DGIT_EXECUTABLE=${GIT_EXECUTABLE}"
            "-DSOURCE_DIR=${PROJECT_SOURCE_DIR}"
            -P "${PROJECT_SOURCE_DIR}/cmake/CheckCppFormatChanged.cmake"
        VERBATIM
    )

    add_custom_target(format DEPENDS dvs_format_cpp)
    add_custom_target(format-check DEPENDS dvs_format_check_cpp)
    add_dependencies(format-check dvs_check_no_playback_qimage)
    if(MSVC)
        set(dvs_msvc_dependency_check
            "${CMAKE_COMMAND}"
            "-DDVS_BINARY_DIR=${CMAKE_BINARY_DIR}"
            "-DDVS_SOURCE_DIR=${PROJECT_SOURCE_DIR}"
            "-DDVS_NINJA_EXECUTABLE=${CMAKE_MAKE_PROGRAM}"
            -P "${PROJECT_SOURCE_DIR}/cmake/CheckMsvcDependencies.cmake"
        )
        add_custom_target(
            dvs_check_msvc_dependencies
            COMMAND ${dvs_msvc_dependency_check}
            DEPENDS dvs_domain
            VERBATIM
        )
        add_dependencies(format-check dvs_check_msvc_dependencies)
        add_dependencies(dvs_lint_prerequisites dvs_check_msvc_dependencies)
        if(BUILD_TESTING)
            add_test(NAME quality.msvc_dependencies COMMAND ${dvs_msvc_dependency_check})
            set_tests_properties(
                quality.msvc_dependencies
                PROPERTIES LABELS "quality;unit;app" TIMEOUT 15
            )
            add_test(
                NAME quality.msvc_dependency_contracts
                COMMAND "${CMAKE_COMMAND}"
                    "-DDVS_TEST_ROOT=${CMAKE_BINARY_DIR}/Testing/dependency-contracts"
                    "-DDVS_NINJA_EXECUTABLE=${CMAKE_MAKE_PROGRAM}"
                    -P "${PROJECT_SOURCE_DIR}/cmake/CheckMsvcDependenciesTests.cmake"
            )
            set_tests_properties(
                quality.msvc_dependency_contracts
                PROPERTIES LABELS "quality;unit;app" TIMEOUT 30
            )
        endif()
    endif()
    # MSVC compile commands generated by Ninja reference per-object module-map response files.
    # Those files do not exist in a fresh build tree until Ninja prepares the corresponding
    # production targets, so make the standalone lint command establish that prerequisite.
    add_dependencies(dvs_lint_prerequisites dvs_check_no_playback_qimage)
    if(DVS_BUILD_DESKTOP)
        add_dependencies(dvs_lint_prerequisites CompareStation CompareStationCli)
    else()
        add_dependencies(dvs_lint_prerequisites dvs_domain dvs_application dvs_presentation_contract)
    endif()

    if(BUILD_TESTING)
        add_test(
            NAME quality.no_playback_qimage
            COMMAND
                "${CMAKE_COMMAND}"
                "-DPROJECT_SOURCE_DIR=${PROJECT_SOURCE_DIR}"
                -P
                "${PROJECT_SOURCE_DIR}/cmake/CheckNoPlaybackQImage.cmake"
        )
        set_tests_properties(
            quality.no_playback_qimage
            PROPERTIES LABELS "quality;architecture" TIMEOUT 10
        )
        add_test(
            NAME quality.no_playback_qimage_contracts
            COMMAND "${CMAKE_COMMAND}"
                "-DDVS_TEST_ROOT=${CMAKE_BINARY_DIR}/Testing/qimage-contracts"
                -P "${PROJECT_SOURCE_DIR}/cmake/CheckNoPlaybackQImageTests.cmake"
        )
        set_tests_properties(
            quality.no_playback_qimage_contracts
            PROPERTIES LABELS "quality;architecture" TIMEOUT 10
        )
    endif()

    if(qmlFiles)
        set(qtToolHints)
        if(DEFINED VCPKG_INSTALLED_DIR AND DEFINED VCPKG_TARGET_TRIPLET)
            list(
                APPEND
                qtToolHints
                "${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}/tools/Qt6/bin"
            )
        endif()

        # Qt host tools must belong to this dependency tree, never an unrelated Qt on PATH.
        find_program(QMLFORMAT_EXECUTABLE NAMES qmlformat PATHS ${qtToolHints} NO_DEFAULT_PATH REQUIRED)
        find_program(QMLLINT_EXECUTABLE NAMES qmllint PATHS ${qtToolHints} NO_DEFAULT_PATH REQUIRED)
        foreach(qtTool IN ITEMS QMLFORMAT_EXECUTABLE QMLLINT_EXECUTABLE)
            cmake_path(GET ${qtTool} PARENT_PATH qtToolDirectory)
            if(NOT qtToolDirectory IN_LIST qtToolHints)
                message(FATAL_ERROR
                    "${qtTool} points outside this build's Qt tree: ${${qtTool}}. "
                    "Clear this cache entry or use build.ps1 -Fresh.")
            endif()
        endforeach()

        set(qmlFileList "${CMAKE_BINARY_DIR}/dvs-qml-format-files.txt")
        string(REPLACE ";" "\n" qmlFileListContents "${qmlFiles}")
        file(GENERATE OUTPUT "${qmlFileList}" CONTENT "${qmlFileListContents}\n")

        add_custom_target(
            dvs_format_qml
            COMMAND "${QMLFORMAT_EXECUTABLE}" -i -w 4 ${qmlFiles}
            COMMAND_EXPAND_LISTS
            VERBATIM
        )
        add_custom_target(
            dvs_format_check_qml
            COMMAND
                "${CMAKE_COMMAND}"
                "-DQMLFORMAT_EXECUTABLE=${QMLFORMAT_EXECUTABLE}"
                "-DFILE_LIST=${qmlFileList}"
                -P
                "${PROJECT_SOURCE_DIR}/cmake/CheckQmlFormat.cmake"
            VERBATIM
        )
        # The generated Dvs.Ui .qmltypes (see docs/adr/0006-qml-type-registration.md) is
        # what lets qmllint resolve the module's types, enums and members; without the
        # import path every Dvs.Ui use is invisible to the analyzer.
        set(dvs_qmllint_args --max-warnings 0)
        set(dvs_qmllint_dependencies)
        if(TARGET dvs_ui_qml_types_generate)
            list(APPEND dvs_qmllint_args -I "${DVS_QML_TYPES_IMPORT_DIR}")
            list(APPEND dvs_qmllint_dependencies dvs_ui_qml_types_generate)
        endif()
        # DS-07: Motion.qml reads the platform's animation setting through the
        # `systemMotionEnabled` context property, guarded by a typeof check so isolated
        # harnesses that do not publish it still work. qmllint cannot resolve context
        # properties for this qrc-loaded module (no qmldir declares them) and flags the
        # guard as an unqualified access, which --max-warnings 0 turns into a failure.
        # The guard is deliberate and pinned by SystemMotionPreferencesTests plus the
        # Motion contract test, so this one file leaves the warning-fatal pass rather
        # than weakening the guard for all 25 Motion instances.
        list(FILTER qmlFiles EXCLUDE REGEX "[/\\\\]Motion[.]qml$")
        add_custom_target(
            dvs_lint_qml
            COMMAND "${QMLLINT_EXECUTABLE}" ${dvs_qmllint_args} ${qmlFiles}
            COMMAND_EXPAND_LISTS
            VERBATIM
        )
        if(dvs_qmllint_dependencies)
            add_dependencies(dvs_lint_qml ${dvs_qmllint_dependencies})
        endif()

        add_dependencies(format dvs_format_qml)
        add_dependencies(format-check dvs_format_check_qml)
        add_dependencies(dvs_lint_prerequisites dvs_lint_qml)
    endif()
endfunction()
