# Product Intent & Boundaries

Implemented behavior lives in code and tests; this file holds only product scope, explicit non-goals, baseline targets, and deferred decisions.

## Mission & Scope

CompareStation is a free, non-profit, silent Windows visual review tool for inspecting motion continuity, compression artifacts, frame interpolation, and alpha edges across 1–3 videos or 1–2 still images (plus lightweight copy-based image editing).

## Explicit Non-Goals

- No audio decoding/playback, no subtitles.
- No media library, project files (`.dvsproj`), or NLE timeline editing.
- No multi-layer Photoshop editor, inpainting, or unprompted batch/dataset tooling (add batch flows only when real review friction demands them).
- No unsigned-to-signed surprise or silent bundling of third-party ML models (SAM2 remains host-provided until D-019 is decided).

## Baseline Targets & Aesthetic

- Performance baseline is 1080p 8-bit SDR video (H.264/HEVC/MPEG-4 Part 2) and 8-bit PNG/JPEG still images, with single-video reverse review prioritized; 4K/HDR is not a current performance promise.
- Visual tone: neutral dark gray, picture-first — chrome recedes behind the media.
- Implemented automated tests are never a substitute for physical-display (≥120 Hz, multi-DPI, ICC/HDR, screen-reader) and clean-Windows release verification.

## Deferred Scope

- HDR rendering/comparison, AV1/VP9 decode support, 16-bit PNG / Deflate TIFF support, finalized 3-source default view (D-008), SAM2 packaging (D-019), high-contrast semantic color remapping (D-042).
