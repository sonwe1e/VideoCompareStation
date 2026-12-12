#include "dvs/domain/RationalRate.h"

#include <limits>
#include <numeric>
#include <string>
#include <utility>

namespace dvs::domain {
namespace {

constexpr std::int64_t kMicrosecondsPerSecond = 1'000'000;

struct DivisionResult final {
    std::int64_t quotient = 0;
    std::int64_t remainder = 0;
};

[[nodiscard]] bool
addChecked(const std::int64_t left, const std::int64_t right, std::int64_t* const result) noexcept {
    if (left > std::numeric_limits<std::int64_t>::max() - right) {
        return false;
    }
    *result = left + right;
    return true;
}

[[nodiscard]] bool multiplyChecked(const std::int64_t left,
                                   const std::int64_t right,
                                   std::int64_t* const result) noexcept {
    if (right != 0 && left > std::numeric_limits<std::int64_t>::max() / right) {
        return false;
    }
    *result = left * right;
    return true;
}

// Computes floor(multiplicand * multiplier / divisor) and the remainder without constructing the
// potentially overflowing product. Inputs are non-negative and divisor is positive.
[[nodiscard]] bool multiplyAndDivide(const std::int64_t multiplicand,
                                     const std::int64_t multiplier,
                                     const std::int64_t divisor,
                                     DivisionResult* const result) noexcept {
    if (multiplicand < 0 || multiplier < 0 || divisor <= 0) {
        return false;
    }

    std::int64_t product = 0;
    if (multiplyChecked(multiplicand, multiplier, &product)) {
        *result = {product / divisor, product % divisor};
        return true;
    }

    // Split off whole multiples of the divisor. For the remaining fraction,
    // the quotient never exceeds the processed multiplier prefix. Adding two
    // residues fits uint64_t even at the largest positive int64_t divisor.
    std::int64_t whole = 0;
    if (!multiplyChecked(multiplicand / divisor, multiplier, &whole)) {
        return false;
    }
    const auto modulus = static_cast<std::uint64_t>(divisor);
    const auto fraction = static_cast<std::uint64_t>(multiplicand % divisor);
    std::uint64_t remainder = 0;
    std::int64_t quotient = 0;
    const auto accumulate = [&](std::uint64_t term) {
        remainder += term;
        if (remainder >= modulus) {
            remainder -= modulus;
            ++quotient;
        }
    };
    for (int bit = 62; bit >= 0; --bit) {
        quotient *= 2;
        accumulate(remainder);
        if ((static_cast<std::uint64_t>(multiplier) & (std::uint64_t{1} << bit)) != 0U) {
            accumulate(fraction);
        }
    }
    result->remainder = static_cast<std::int64_t>(remainder);
    return addChecked(whole, quotient, &result->quotient);
}

[[nodiscard]] MediaError rationalError(const MediaErrorCode code, std::string technicalDetail) {
    return makeMediaError(
        code, MediaOperation::kRationalConversion, std::nullopt, false, std::move(technicalDetail));
}

enum class Rounding { Ceiling, Nearest };

[[nodiscard]] Result<MediaTime>
frameTime(const RationalRate& rate, FrameId frameId, Rounding rounding) {
    if (!frameId.isValid()) {
        return Result<MediaTime>::failure(rationalError(MediaErrorCode::kInvalidFrameId,
                                                        "Frame ID must be zero-based and finite."));
    }

    // Convert directly for ordinary media. For large products, separate
    // integral seconds before scaling the remaining fraction to microseconds.
    DivisionResult scaled;
    std::int64_t ticks = 0;
    std::int64_t micros = 0;
    const auto divisor = rate.numerator();
    if (multiplyChecked(frameId.value(), rate.denominator(), &ticks) &&
        multiplyChecked(ticks, kMicrosecondsPerSecond, &micros)) {
        scaled = {micros / divisor, micros % divisor};
    } else {
        DivisionResult seconds;
        if (!multiplyAndDivide(frameId.value(), rate.denominator(), divisor, &seconds) ||
            !multiplyChecked(seconds.quotient, kMicrosecondsPerSecond, &micros) ||
            !multiplyAndDivide(seconds.remainder, kMicrosecondsPerSecond, divisor, &scaled) ||
            !addChecked(micros, scaled.quotient, &scaled.quotient)) {
            return Result<MediaTime>::failure(
                rationalError(MediaErrorCode::kArithmeticOverflow,
                              "Frame-to-microsecond conversion overflowed."));
        }
    }
    const bool carry = rounding == Rounding::Ceiling
                           ? scaled.remainder != 0
                           : scaled.remainder >= divisor - scaled.remainder;
    if (carry && !addChecked(scaled.quotient, 1, &scaled.quotient)) {
        return Result<MediaTime>::failure(rationalError(
            MediaErrorCode::kArithmeticOverflow,
            rounding == Rounding::Ceiling ? "Frame-to-microsecond ceiling overflowed."
                                          : "Frame-to-microsecond rounding overflowed."));
    }
    return Result<MediaTime>::success(MediaTime{scaled.quotient});
}

} // namespace

Result<RationalRate> RationalRate::create(const std::int64_t numerator,
                                          const std::int64_t denominator) {
    if (numerator <= 0 || denominator <= 0) {
        return Result<RationalRate>::failure(
            rationalError(MediaErrorCode::kInvalidRate,
                          "Frame-rate numerator and denominator must be positive."));
    }

    const std::int64_t divisor = std::gcd(numerator, denominator);
    return Result<RationalRate>::success(RationalRate{numerator / divisor, denominator / divisor});
}

double RationalRate::displayFps() const noexcept {
    return static_cast<double>(numerator_) / static_cast<double>(denominator_);
}

Result<MediaTime> RationalRate::frameStartTime(const FrameId frameId) const {
    return frameTime(*this, frameId, Rounding::Ceiling);
}

Result<MediaTime> RationalRate::frameStartTimeRounded(const FrameId frameId) const {
    return frameTime(*this, frameId, Rounding::Nearest);
}

Result<FrameId> RationalRate::frameAtOrBefore(const MediaTime time) const {
    if (time.microseconds() < 0) {
        return Result<FrameId>::failure(
            rationalError(MediaErrorCode::kInvalidArgument,
                          "A canonical frame cannot be derived from negative time."));
    }

    DivisionResult scaled;
    if (!multiplyAndDivide(time.microseconds(), numerator_, denominator_, &scaled)) {
        return Result<FrameId>::failure(rationalError(
            MediaErrorCode::kArithmeticOverflow, "Microsecond-to-frame conversion overflowed."));
    }

    const std::int64_t frameValue = scaled.quotient / kMicrosecondsPerSecond;
    const FrameId frameId{frameValue};
    if (!frameId.isValid()) {
        return Result<FrameId>::failure(
            rationalError(MediaErrorCode::kArithmeticOverflow,
                          "Converted frame ID is outside the canonical range."));
    }
    return Result<FrameId>::success(frameId);
}

Result<MediaTime> RationalRate::frameIntervalCeiling() const {
    DivisionResult interval;
    if (!multiplyAndDivide(denominator_, kMicrosecondsPerSecond, numerator_, &interval)) {
        return Result<MediaTime>::failure(rationalError(MediaErrorCode::kArithmeticOverflow,
                                                        "Frame interval conversion overflowed."));
    }

    std::int64_t microseconds = interval.quotient;
    if (interval.remainder != 0) {
        if (!addChecked(microseconds, 1, &microseconds)) {
            return Result<MediaTime>::failure(rationalError(MediaErrorCode::kArithmeticOverflow,
                                                            "Frame interval ceiling overflowed."));
        }
    }
    return Result<MediaTime>::success(MediaTime{microseconds});
}

} // namespace dvs::domain
