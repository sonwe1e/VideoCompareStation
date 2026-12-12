#include "dvs/application/FrameMapping.h"

#include <algorithm>
#include <limits>

namespace dvs::application {

std::vector<SourceFrameOffset> resolveSourceFrameMappings(const FrameMappingContext& context,
                                                          const domain::FrameId canonicalFrame) {
    std::vector<SourceFrameOffset> mappings{context.offsets.begin(), context.offsets.end()};
    const auto assign = [&mappings](const SourceFrameOffset& mapping) {
        const auto it = std::ranges::find(mappings, mapping.sourceId, &SourceFrameOffset::sourceId);
        if (it == mappings.end()) {
            mappings.push_back(mapping);
        } else {
            *it = mapping;
        }
    };
    if (context.mode == AlignmentMode::Timestamp && context.canonicalTimeline.has_value() &&
        context.sources != nullptr) {
        const auto canonicalTimeRes =
            domain::canonicalFrameStartTime(*context.canonicalTimeline, canonicalFrame);
        if (canonicalTimeRes.hasValue()) {
            const auto canonicalTime = canonicalTimeRes.value();
            for (const domain::ComparisonSource& source : context.sources->sources()) {
                if (source.id == context.sources->canonicalSourceId()) {
                    continue;
                }
                SourceFrameOffset mapping{
                    .sourceId = source.id,
                    .frames = 0,
                    .matchKind = FrameMatchKind::Missing,
                    .confidence = 0.0F,
                };
                std::optional<domain::FrameId> timeMapped;
                const auto sourceTimelineIt =
                    std::ranges::find(context.timelines, source.id, &SourceTimelineView::sourceId);
                if (sourceTimelineIt != context.timelines.end() && sourceTimelineIt->timeline) {
                    // Parity with the CFR path below: a canonical time past the timeline's
                    // estimated end is Missing instead of a held last frame presented as
                    // a time match.
                    if (!canonicalTimeBeyondSourceTimeline(*sourceTimelineIt->timeline,
                                                           canonicalTime)) {
                        auto mapped = sourceTimelineIt->timeline->frameAtOrBefore(canonicalTime);
                        if (mapped) {
                            timeMapped = mapped.value();
                        }
                    }
                } else if (source.descriptor.frameRate.has_value()) {
                    auto mapped = source.descriptor.frameRate->frameAtOrBefore(canonicalTime);
                    if (mapped) {
                        timeMapped = mapped.value();
                    }
                }
                if (timeMapped.has_value()) {
                    const auto manual =
                        std::ranges::find(context.offsets, source.id, &SourceFrameOffset::sourceId);
                    const auto offset = manual == context.offsets.end() ? 0 : manual->frames;
                    const auto base = timeMapped->value();
                    const auto count = source.descriptor.frameCount.value;
                    const auto end = count > 0 ? count : std::numeric_limits<std::int64_t>::max();
                    if (offset >= -base && offset < end - base) {
                        const auto targetFrame = base + offset;
                        mapping.matchKind = FrameMatchKind::TimeAligned;
                        mapping.confidence = 1.0F;
                        mapping.frames = targetFrame - canonicalFrame.value();
                    }
                }
                assign(mapping);
            }
        }
    } else {
        for (const SequenceAlignmentResult& map : context.sequenceMaps) {
            if (!canonicalFrame.isValid() ||
                static_cast<std::size_t>(canonicalFrame.value()) >= map.entries.size()) {
                continue;
            }
            // Nonempty validated segments partition the timeline by inclusive end.
            const auto segment = std::ranges::lower_bound(
                map.segments, canonicalFrame, {}, &SequenceAlignmentSegment::lastCanonicalFrame);
            if (segment != map.segments.end() && segment->firstCanonicalFrame <= canonicalFrame &&
                segment->state != AlignmentSegmentState::Accepted) {
                continue;
            }
            const SequenceAlignmentEntry& entry =
                map.entries[static_cast<std::size_t>(canonicalFrame.value())];
            if (entry.canonicalFrameId != canonicalFrame) {
                continue;
            }
            SourceFrameOffset mapping{
                .sourceId = map.sourceId,
                .frames = 0,
                .matchKind = entry.matchKind,
                .confidence = entry.confidence,
            };
            if (entry.sourceFrameId.has_value()) {
                mapping.frames = entry.sourceFrameId->value() - canonicalFrame.value();
            } else {
                mapping.matchKind = FrameMatchKind::Missing;
            }
            assign(mapping);
        }
    }
    if (context.sources != nullptr && context.mode == AlignmentMode::ManualAnchor) {
        for (const SourceAlignmentAnchors& anchors : context.anchors) {
            const domain::ComparisonSource* const source = context.sources->find(anchors.sourceId);
            if (source == nullptr) {
                continue;
            }
            const auto mapping =
                mapFrameWithAnchors(anchors, canonicalFrame, source->descriptor.frameCount.value);
            if (mapping) {
                assign(*mapping);
            }
        }
    }
    return mappings;
}

} // namespace dvs::application
