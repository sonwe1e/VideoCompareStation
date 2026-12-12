include(GoogleTest)

add_executable(
    dvs_application_unit_tests
    AlignmentTests.cpp
    AlignmentWorkEstimatorTests.cpp
    ClipExportPlannerTests.cpp
    CommandHistoryTests.cpp
    ContractCompileTests.cpp
    ComparisonExactnessTests.cpp
    ComparisonMetricsTests.cpp
    IssueRecordTests.cpp
    MediaPathsTests.cpp
    PlaybackCoordinatorTests.cpp
    PlaybackEvidenceTests.cpp
    PlaybackLatencyReservoirTests.cpp
    PlaybackTraceTests.cpp
    PrefetchSchedulerTests.cpp
    SampleExportPlannerTests.cpp
)
target_link_libraries(
    dvs_application_unit_tests
    PRIVATE
        dvs_application
        dvs::test_dependencies
)

target_include_directories(dvs_application_unit_tests PRIVATE "${PROJECT_SOURCE_DIR}/src/application/src")
dvs_apply_project_warnings(dvs_application_unit_tests)
set_target_properties(dvs_application_unit_tests PROPERTIES FOLDER "Tests/Unit/Application")

dvs_add_gtest(
    TARGET dvs_application_unit_tests
    TEST_PREFIX "application."
    LAYER unit
    MODULE application
    TIMEOUT 10
)
