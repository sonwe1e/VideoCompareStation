include(GoogleTest)

add_executable(
    dvs_media_component_tests
    ClipExportOriginTests.cpp
    ClipExportPublicationTests.cpp
    ClipExportWriterTests.cpp
    MultiSourceFrameProviderTests.cpp
    FrameSetAssemblerTests.cpp
    FrameTimelineIndexTests.cpp
    MediaProbeTests.cpp
    PairMetricsServiceTests.cpp
    PreviewThumbnailServiceTests.cpp
    ProbeTimelineContractTests.cpp
    SignatureCacheTests.cpp
    SampleExportWriterTests.cpp
    SourceDecodeActorTests.cpp
    SourceFrameCacheTests.cpp
    SoftwareDecoderTests.cpp
    StillImageDecoderTests.cpp
)
target_link_libraries(
    dvs_media_component_tests
    PRIVATE
        dvs_media_ffmpeg
        dvs_graphics_d3d11
        dvs::ffmpeg_dependencies
        dvs::json_dependencies
        dvs::test_dependencies
        dvs::test_support
)
target_compile_definitions(
    dvs_media_component_tests
    PRIVATE
        DVS_MEDIA_FIXTURE_DIR="${PROJECT_SOURCE_DIR}/tests/fixtures/media"
        DVS_IMAGE_FIXTURE_DIR="${PROJECT_SOURCE_DIR}/tests/fixtures/images"
)
target_include_directories(
    dvs_media_component_tests
    PRIVATE
        "${PROJECT_SOURCE_DIR}/src/media_ffmpeg/src"
        "${PROJECT_SOURCE_DIR}/src/platform_windows/src/support"
)

dvs_apply_project_warnings(dvs_media_component_tests)
set_target_properties(dvs_media_component_tests PROPERTIES FOLDER "Tests/Component/Media")

# The optional Game DVR capture walks every ordinal backwards with a cold seek.
set(gameDvrCase "SoftwareDecoderTests.ExactDecodeWalksEveryOrdinalOfProvidedGameDvrCapture")
dvs_add_gtest(
    TARGET dvs_media_component_tests
    TEST_PREFIX "media."
    LAYER component
    MODULE media_ffmpeg
    EXTRA_LABELS media_software
    TEST_FILTER "-SoftwareDecoderHardwareTests.*:${gameDvrCase}"
    TIMEOUT 10
)

dvs_add_gtest(
    TARGET dvs_media_component_tests
    TEST_PREFIX "media."
    LAYER component
    MODULE media_ffmpeg
    EXTRA_LABELS media_software
    TEST_FILTER "${gameDvrCase}"
    TIMEOUT 300
)

dvs_add_gtest(
    TARGET dvs_media_component_tests
    TEST_PREFIX "media."
    LAYER component
    MODULE media_ffmpeg
    EXTRA_LABELS hardware d3d11va
    TEST_FILTER "SoftwareDecoderHardwareTests.*"
    TIMEOUT 10
)

# Opt-in assessment benchmark. Never substitute it for the real D3D11VA playback gates.
add_executable(dvs_pair_metrics_performance_tests PairMetricsPerformanceTests.cpp)
target_link_libraries(
    dvs_pair_metrics_performance_tests
    PRIVATE dvs_media_ffmpeg dvs::test_dependencies
)
dvs_apply_project_warnings(dvs_pair_metrics_performance_tests)
set_target_properties(dvs_pair_metrics_performance_tests PROPERTIES FOLDER "Tests/Performance")
dvs_add_gtest(
    TARGET dvs_pair_metrics_performance_tests
    TEST_PREFIX "metrics-performance."
    LAYER component
    MODULE media_ffmpeg
    EXTRA_LABELS performance media_software
    TIMEOUT 600
)
