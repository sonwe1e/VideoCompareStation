#pragma once

#include "dvs/application/Alignment.h"
#include "dvs/domain/ValidatedComparisonSet.h"

namespace dvs::application::detail {

enum class AlignmentOrigin { Analysis, Cache };

// Returns nullptr for a valid result set. Only live proposals may still need review.
[[nodiscard]] const char* sequenceAlignmentError(const domain::ValidatedComparisonSet& sources,
                                                 std::span<const SequenceAlignmentResult> results,
                                                 AlignmentOrigin origin) noexcept;

[[nodiscard]] SequenceAlignmentSummary
summarizeSequenceAlignment(const SequenceAlignmentResult& result);

} // namespace dvs::application::detail
