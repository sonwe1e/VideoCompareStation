add_library(dvs_test_support INTERFACE)
add_library(dvs::test_support ALIAS dvs_test_support)
target_include_directories(
    dvs_test_support
    INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/support/include"
)

if(DVS_BUILD_DESKTOP)
    # All repository scripts require PowerShell 7; Windows PowerShell 5.1 cannot run them.
    if(DEFINED DVS_POWERSHELL_EXECUTABLE AND NOT EXISTS "${DVS_POWERSHELL_EXECUTABLE}")
        unset(DVS_POWERSHELL_EXECUTABLE CACHE)
    endif()
    find_program(
        DVS_POWERSHELL_EXECUTABLE
        NAMES pwsh
        HINTS "$ENV{ProgramFiles}/PowerShell/7"
        DOC "PowerShell 7 or later used by repository script tests"
        REQUIRED
    )
    execute_process(
        COMMAND "${DVS_POWERSHELL_EXECUTABLE}" -NoLogo -NoProfile
                -Command "$PSVersionTable.PSVersion.ToString()"
        RESULT_VARIABLE dvs_powershell_result
        OUTPUT_VARIABLE dvs_powershell_version
        ERROR_VARIABLE dvs_powershell_error
        OUTPUT_STRIP_TRAILING_WHITESPACE
        TIMEOUT 10
    )
    if(NOT dvs_powershell_result EQUAL 0 OR
       NOT dvs_powershell_version MATCHES "^[0-9]+\\.[0-9]+" OR
       dvs_powershell_version VERSION_LESS "7.0")
        message(FATAL_ERROR
            "Repository script tests require PowerShell 7 or later. "
            "Set DVS_POWERSHELL_EXECUTABLE to pwsh; '${DVS_POWERSHELL_EXECUTABLE}' "
            "reported '${dvs_powershell_version}': ${dvs_powershell_error}")
    endif()

    dvs_add_test(
        NAME quality.build-scripts
        LAYER unit
        MODULE app
        # Native child-process contracts also run inside the one-CPU background budget.
        TIMEOUT 600
        COMMAND
            "${DVS_POWERSHELL_EXECUTABLE}"
            -NoLogo
            -NoProfile
            -File "${PROJECT_SOURCE_DIR}/tools/quality/check-build-scripts.ps1"
    )

    dvs_add_test(
        NAME quality.gate-runner
        LAYER unit
        MODULE app
        TIMEOUT 120
        COMMAND
            "${DVS_POWERSHELL_EXECUTABLE}" -NoLogo -NoProfile
            -File "${PROJECT_SOURCE_DIR}/tests/unit/app/QualityGateRunnerTests.ps1"
            -TestRoot "${CMAKE_BINARY_DIR}/Testing"
    )
    dvs_add_test(
        NAME quality.resource-limits
        LAYER unit
        MODULE app
        TIMEOUT 60
        COMMAND
            "${DVS_POWERSHELL_EXECUTABLE}"
            -NoLogo
            -NoProfile
            -File "${PROJECT_SOURCE_DIR}/tools/quality/check-resource-limits.ps1"
            -BuildDirectory "${CMAKE_BINARY_DIR}"
    )

    dvs_add_test(
        NAME quality.script-integrity
        LAYER unit
        MODULE app
        TIMEOUT 60
        COMMAND
            "${DVS_POWERSHELL_EXECUTABLE}"
            -NoLogo
            -NoProfile
            -File "${PROJECT_SOURCE_DIR}/tools/quality/check-script-integrity.ps1"
    )

    dvs_add_test(
        NAME quality.hardcoded-paths
        LAYER unit
        MODULE app
        TIMEOUT 60
        COMMAND
            "${DVS_POWERSHELL_EXECUTABLE}"
            -NoLogo
            -NoProfile
            -File "${PROJECT_SOURCE_DIR}/tools/quality/check-hardcoded-paths.ps1"
    )

    # A QML/JS file nobody registers in the module qrc leaves the window unable to load while
    # the build stays green, then shows up as a pile of unrelated red tests (batch-B lesson).
    # The guard keeps the qrc and the source tree identical in both directions.
    dvs_add_test(
        NAME quality.qml-resources
        LAYER unit
        MODULE app
        TIMEOUT 60
        COMMAND
            "${DVS_POWERSHELL_EXECUTABLE}"
            -NoLogo
            -NoProfile
            -File "${PROJECT_SOURCE_DIR}/tools/quality/check-qml-resources.ps1"
    )

    # A key added to the high-contrast table without the matching Theme.qml delegation is dead
    # weight: the table says the key follows the system palette while the property keeps the
    # product colour, and no test notices. This keeps the table and its delegate in step in both
    # directions, and the script asserts its own check count so a broken parse cannot pass.
    dvs_add_test(
        NAME quality.theme-mapping
        LAYER unit
        MODULE app
        TIMEOUT 60
        COMMAND
            "${DVS_POWERSHELL_EXECUTABLE}"
            -NoLogo
            -NoProfile
            -File "${PROJECT_SOURCE_DIR}/tools/quality/check-theme-mapping.ps1"
    )

    # A dependency edit that swaps a port or version quietly turns into a long rebuild later. The
    # baseline names every installed package; drift fails here with the exact entries.
    dvs_add_test(
        NAME quality.vcpkg-baseline
        LAYER unit
        MODULE app
        TIMEOUT 60
        COMMAND
            "${DVS_POWERSHELL_EXECUTABLE}"
            -NoLogo
            -NoProfile
            -File "${PROJECT_SOURCE_DIR}/tools/quality/check-vcpkg-baseline.ps1"
    )

    # A source file that re-declares a macro CMake already defines breaks /WX builds, and only in a
    # tree that recompiles that file - which is how the release preset broke while dev stayed green.
    dvs_add_test(
        NAME quality.global-define-duplicates
        LAYER unit
        MODULE app
        TIMEOUT 60
        COMMAND
            "${DVS_POWERSHELL_EXECUTABLE}"
            -NoLogo
            -NoProfile
            -File "${PROJECT_SOURCE_DIR}/tools/quality/check-global-define-duplicates.ps1"
    )

    # An instance objectName replaces the name the component gives itself, which no QML file can
    # report and no behaviour test notices until something looks the component up by that name.
    dvs_add_test(
        NAME quality.objectname-shadowing
        LAYER unit
        MODULE app
        TIMEOUT 60
        COMMAND
            "${DVS_POWERSHELL_EXECUTABLE}"
            -NoLogo
            -NoProfile
            -File "${PROJECT_SOURCE_DIR}/tools/quality/check-objectname-shadowing.ps1"
    )
    # Accessibility metadata is inherited and invisible: a dropped binding still draws and clicks,
    # it just goes silent for a screen reader. No behaviour test notices that.
    dvs_add_test(
        NAME quality.accessibility-anchors
        LAYER unit
        MODULE app
        TIMEOUT 60
        COMMAND
            "${DVS_POWERSHELL_EXECUTABLE}"
            -NoLogo
            -NoProfile
            -File "${PROJECT_SOURCE_DIR}/tools/quality/check-accessibility-anchors.ps1"
    )
    # A test that no development group selects is still covered by an unfiltered run, but the
    # documented loop would skip it: the author runs their group, sees green, and never exercised
    # the change. The list has to come from ctest, because gtest cases only exist once it runs.
    dvs_add_test(
        NAME quality.test-group-coverage
        LAYER unit
        MODULE app
        TIMEOUT 180
        COMMAND
            "${DVS_POWERSHELL_EXECUTABLE}"
            -NoLogo
            -NoProfile
            -File "${PROJECT_SOURCE_DIR}/tools/quality/check-test-group-coverage.ps1"
            -BinaryDir "${CMAKE_BINARY_DIR}"
            -BuildScript "${PROJECT_SOURCE_DIR}/tools/build/build.ps1"
            -CTestExecutable "${CMAKE_CTEST_COMMAND}"
    )
    # The entry-point smoke tests are the only place the shipped binaries are started for real; a
    # renamed or deleted one leaves the suite green while the entry points stop being exercised.
    dvs_add_test(
        NAME quality.entry-tests
        LAYER unit
        MODULE app
        TIMEOUT 120
        COMMAND
            "${DVS_POWERSHELL_EXECUTABLE}"
            -NoLogo
            -NoProfile
            -File "${PROJECT_SOURCE_DIR}/tools/quality/check-entry-tests.ps1"
            -BuildDirectory "${CMAKE_BINARY_DIR}"
    )
    # Both nested CTest runs discover GoogleTest targets using the same per-target JSON files.
    set_tests_properties(quality.test-group-coverage quality.entry-tests
        PROPERTIES RESOURCE_LOCK ctest_discovery)
    # Design-token drift ratchet: no QML font size, radius, duration, spacing or sub-32px
    # interactive target may grow past the recorded baseline without a token behind it.
    dvs_add_test(
        NAME quality.qml-token-literals
        LAYER unit
        MODULE app
        TIMEOUT 60
        COMMAND
            "${DVS_POWERSHELL_EXECUTABLE}"
            -NoLogo
            -NoProfile
            -File "${PROJECT_SOURCE_DIR}/tools/quality/check-qml-token-literals.ps1"
    )
    # Executable architecture, naming, sync, and fixture-manifest contracts replacing prose rules.
    dvs_add_test(
        NAME quality.code-contracts
        LAYER unit
        MODULE app
        TIMEOUT 60
        COMMAND
            "${DVS_POWERSHELL_EXECUTABLE}"
            -NoLogo
            -NoProfile
            -File "${PROJECT_SOURCE_DIR}/tools/quality/check-repository-guide.ps1"
    )
endif()

dvs_add_test(
    NAME quality.architecture
    LAYER unit
    MODULE app
    TIMEOUT 60
    COMMAND
        "${CMAKE_COMMAND}"
        "-DDVS_ARCHITECTURE=${PROJECT_SOURCE_DIR}/cmake/Architecture.cmake"
        "-DDVS_TEST_ROOT=${CMAKE_BINARY_DIR}/Testing/architecture"
        "-DDVS_GENERATOR=${CMAKE_GENERATOR}"
        -P "${PROJECT_SOURCE_DIR}/cmake/CheckArchitectureTests.cmake"
)

# The generated Dvs.Ui .qmltypes feeds qmllint/qmlls; the generation step itself must
# reject drifted or corrupted descriptions with counted checks. The driver runs the real
# script against a valid baseline plus eight counterexamples and asserts its own counts.
dvs_add_test(
    NAME quality.qmltypes_contract
    LAYER unit
    MODULE app
    TIMEOUT 30
    COMMAND
        "${CMAKE_COMMAND}"
        "-DDVS_QMLTYPES_SCRIPT=${PROJECT_SOURCE_DIR}/cmake/NormalizeQmlTypes.cmake"
        "-DDVS_TEST_ROOT=${CMAKE_BINARY_DIR}/Testing/qmltypes-contract"
        -P "${PROJECT_SOURCE_DIR}/cmake/CheckQmlTypesContractTests.cmake"
)

add_subdirectory(unit)
if(DVS_BUILD_ADAPTERS OR DVS_BUILD_UI)
    add_subdirectory(component)
endif()
if(DVS_BUILD_DESKTOP)
    add_subdirectory(hardware)
    add_subdirectory(smoke)
endif()
