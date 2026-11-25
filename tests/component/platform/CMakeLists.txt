include(GoogleTest)

add_executable(
    dvs_platform_component_tests
    AtomicFilePublisherTests.cpp
    CpuNv12FrameResourceTests.cpp
    FrameBudgetTests.cpp
    FrameMailboxTests.cpp
    PresentationAckMailboxTests.cpp
    PresentationStatisticsProbeTests.cpp
    ProcessTelemetryTests.cpp
 SystemMotionPreferencesTests.cpp
    SourceIdentityServiceTests.cpp
    SteadyDeadlineSchedulerTests.cpp
    TraceSinkTests.cpp
)
target_link_libraries(
    dvs_platform_component_tests
    PRIVATE
        dvs_platform_windows
        dvs::test_dependencies
        dvs::test_support
)
target_include_directories(
    dvs_platform_component_tests
    PRIVATE
        "${PROJECT_SOURCE_DIR}/src/platform_windows/src/support"
        "${PROJECT_SOURCE_DIR}/src/platform_windows/src/graphics"
)

dvs_apply_project_warnings(dvs_platform_component_tests)
set_target_properties(dvs_platform_component_tests PROPERTIES FOLDER "Tests/Component/Platform")

dvs_add_gtest(
    TARGET dvs_platform_component_tests
    TEST_PREFIX "platform."
    LAYER component
    MODULE platform_windows
    TIMEOUT 10
)

add_executable(
    dvs_graphics_device_broker_component_tests
    GpuTransferActorTests.cpp
    GraphicsDeviceBrokerTests.cpp
    ../ui/ComparisonSurfaceTests.cpp
    ../ui/RenderAckRelayTests.cpp
)
target_link_libraries(
    dvs_graphics_device_broker_component_tests
    PRIVATE
        dvs_platform_windows
        dvs_ui_qml
        dvs::qt_dependencies
        GTest::gtest
)
target_include_directories(
    dvs_graphics_device_broker_component_tests
    PRIVATE
        "${PROJECT_SOURCE_DIR}/src/platform_windows/src/graphics"
        "${PROJECT_SOURCE_DIR}/src/ui_qml/src/comparison"
        "${PROJECT_SOURCE_DIR}/tests/component/ui"
)
target_compile_definitions(
    dvs_graphics_device_broker_component_tests
    PRIVATE DVS_QML_SOURCE_DIR="${PROJECT_SOURCE_DIR}/src/ui_qml/qml"
)

dvs_apply_project_warnings(dvs_graphics_device_broker_component_tests)
set_target_properties(
    dvs_graphics_device_broker_component_tests
    PROPERTIES FOLDER "Tests/Component/Platform"
)

set(dvs_decoder_surface_tests
    GpuTransferActorTests.PublishesDecoderOwnedNv12ArraySlicesWithoutACopy
    GpuTransferActorTests.HardwareOnlySetPublishesWithoutAnImmediateContextFlush
    GpuTransferActorTests.ProbePixelReadsNv12ArraySliceVisibleRegionCodeValues
    GpuTransferActorTests.ProbePixelReadsP010ArraySliceTenBitCodeValues
)
string(JOIN ":" dvs_decoder_surface_filter ${dvs_decoder_surface_tests})

dvs_add_gtest(
    TARGET dvs_graphics_device_broker_component_tests
    TEST_PREFIX "platform."
    LAYER component
    MODULE platform_windows
    EXTRA_LABELS ui_qml graphics warp
    TEST_FILTER "-${dvs_decoder_surface_filter}"
    TIMEOUT 20
    RUN_SERIAL
    ENVIRONMENT QSG_RENDER_LOOP=threaded
)

# These cases explicitly create HARDWARE video devices and DECODER-bound surfaces.
# Keep their identities and assertions in the manual hardware preset, outside WARP CI.
dvs_add_gtest(
    TARGET dvs_graphics_device_broker_component_tests
    TEST_PREFIX "platform."
    LAYER component
    MODULE platform_windows
    EXTRA_LABELS ui_qml graphics hardware d3d11va
    TEST_FILTER "${dvs_decoder_surface_filter}"
    TIMEOUT 20
    RUN_SERIAL
    ENVIRONMENT QSG_RENDER_LOOP=threaded
)

# Exercise the native video node below the production popup, not only a QML color backdrop.
# QT_SCALE_FACTOR multiplies the system DPR; the test records the effective DPR and grab size.
foreach(dvs_drop_scale IN ITEMS 1 1.25 1.5 2)
    string(REPLACE "." "_" dvs_drop_scale_name "${dvs_drop_scale}")
    add_test(
        NAME "platform.DropConfirmationVideoOcclusion.scale-${dvs_drop_scale_name}"
        COMMAND "$<TARGET_FILE:dvs_graphics_device_broker_component_tests>"
            --gtest_filter=ComparisonSurfaceWarpTests.DropConfirmationChromeStaysOpaqueOverVideo
    )
    set_tests_properties(
        "platform.DropConfirmationVideoOcclusion.scale-${dvs_drop_scale_name}"
        PROPERTIES
            LABELS "component;platform_windows;ui_qml;graphics;warp"
            TIMEOUT 60
            RUN_SERIAL TRUE
            ENVIRONMENT "QSG_RENDER_LOOP=threaded;QT_SCALE_FACTOR=${dvs_drop_scale}"
    )
endforeach()
