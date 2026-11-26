#ifndef DVS_APP_STARTUP_MODULE_CHECK_H_INCLUDED
#define DVS_APP_STARTUP_MODULE_CHECK_H_INCLUDED

#include <cstddef>
#include <span>
#include <string_view>

namespace dvs::app {

// Compares the adapter module names this build actually linked against with the set the startup
// self-check expects. A mismatch means the published composition pulled in a different adapter set,
// which is a packaging error rather than a runtime one.
//
// This lives outside CliMain.cpp on purpose: the comparison used to sit inline in main(), so the
// failure branch had never been executed by any test - a check whose "returns failure" path has no
// evidence is only half a check. Order matters: the two lists are positional.
[[nodiscard]] constexpr bool startupModulesMatch(const std::span<const std::string_view> expected,
                                                 const std::span<const std::string_view> actual) {
    if (expected.size() != actual.size()) {
        return false;
    }
    for (std::size_t index = 0; index < expected.size(); ++index) {
        if (expected[index] != actual[index]) {
            return false;
        }
    }
    return true;
}

} // namespace dvs::app

#endif // DVS_APP_STARTUP_MODULE_CHECK_H_INCLUDED
