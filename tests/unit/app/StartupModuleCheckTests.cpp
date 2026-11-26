#include "StartupModuleCheck.h"

#include <array>
#include <gtest/gtest.h>
#include <string_view>

namespace {

constexpr std::array<std::string_view, 4> kExpected{
    std::string_view{"dvs_platform_windows"},
    std::string_view{"dvs_media_ffmpeg"},
    std::string_view{"dvs_persistence_json"},
    std::string_view{"dvs_ui_qml"},
};

} // namespace

// The positive case is the one the real binary exercises on every --startup-check run.
TEST(StartupModuleCheckTests, AcceptsTheExpectedModuleSet) {
    EXPECT_TRUE(dvs::app::startupModulesMatch(kExpected, kExpected));
}

// The negative cases are the point of this file: the failure branch used to live inline in main(),
// so "returns failure on a wrong set" had no evidence at all.
TEST(StartupModuleCheckTests, RejectsAMissingAdapter) {
    constexpr std::array<std::string_view, 3> missing{
        std::string_view{"dvs_platform_windows"},
        std::string_view{"dvs_media_ffmpeg"},
        std::string_view{"dvs_persistence_json"},
    };
    EXPECT_FALSE(dvs::app::startupModulesMatch(kExpected, missing));
    EXPECT_FALSE(dvs::app::startupModulesMatch(missing, kExpected));
}

TEST(StartupModuleCheckTests, RejectsAReorderedModuleSet) {
    constexpr std::array<std::string_view, 4> reordered{
        std::string_view{"dvs_media_ffmpeg"},
        std::string_view{"dvs_platform_windows"},
        std::string_view{"dvs_persistence_json"},
        std::string_view{"dvs_ui_qml"},
    };
    EXPECT_FALSE(dvs::app::startupModulesMatch(kExpected, reordered));
}

TEST(StartupModuleCheckTests, RejectsOneWrongNameOfTheSameLength) {
    constexpr std::array<std::string_view, 4> wrongLast{
        std::string_view{"dvs_platform_windows"},
        std::string_view{"dvs_media_ffmpeg"},
        std::string_view{"dvs_persistence_json"},
        std::string_view{"dvs_ui_widgets"},
    };
    EXPECT_FALSE(dvs::app::startupModulesMatch(kExpected, wrongLast));
}
