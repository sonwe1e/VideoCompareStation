# Domain & Architecture Invariants

Only irreducible domain semantics, rejected-alternative rationale, and external environment pitfalls live here. Types, constants, layer allow-lists, and mechanical contracts live in code and `tools/quality/`.

## Core Product & Session Invariants

- **Complete canonical frame sets**: 1–3 video sources share one canonical timeline; never publish split/partial frame sets across sources.
- **Mismatched metadata is a warning, never fatal**: differing frame counts, frame rates, durations, resolutions, or color metadata warn and remain openable.
- **Strict Index is default**: frame-step (`±1`) advances canonical positions (never a cache cursor). Never silently interpolate, repeat last frames, or trim to hide missing/duplicate frames or model errors; diff views must keep pixel-exact vs resampled/color-converted/aligned states visibly distinct.
- **Reference ≠ Timeline Master (ADR 0004)**: assigning or removing `ComparisonRole::kReference` (GT) must never rewrite timeline master, range, alignment, or VFR index.
- **Identity over slot ordinals (ADR 0004)**: active comparison pairs are session `SourceId` / media-identity pairs (`ComparisonPair`), never persisted A/B/C edge ordinals. `SourceId` is an interim session-order slot, not a cross-session file key; cross-topology remapping must match by media identity and refuse (never silently substitute a candidate or neighbor) when a reference or focused source disappears.
- **Direct originals over proxies**: open original media directly by default; only consider proxies if originals cannot seek/render reliably or the user explicitly chooses fast preview.
- **Single coordinator event loop (ADR 0002)**: one coordinator worker owns mutable playback session state and publishes immutable snapshots; extracted workflows must not add competing queues, clocks, or state machines.
- **No parallel presentation enums (ADR 0001)**: extend `dvs_presentation_contract` rather than defining parallel comparison enums in QML/Qt.

## Metrics, Color & Trace Semantics

- **CPU metrics scope (ADR 0005)**: CPU video metrics score full-frame decoded RGBA8 (RGB only, Alpha excluded, BT.709 luma weights, fractional luma in `(0, 1)` counts at threshold 0 only). They diverge from GPU NV12/P010 rendering and exclude rotation/SAR/ROI unless explicitly modeled. Any GPU/SIMD backend must differential-test against `computeRgbAbsoluteMetrics`; extending inputs (e.g. ROI/conversion) requires extending cache identity first.
- **Independent color engine**: Qt `QColorSpace` is intentionally used for SDR→sRGB display conversion so LittleCMS stays an independent verification reference (if the app ever adopts LittleCMS, fixture conversions cease to be independent). Probe reads the decoded buffer while display shows converted sRGB; ICC toggle is session-only and display-only.
- **Trace schema v1 & D06 naming**: `TraceEventKind` IDs are append-only; semantic changes require a new `traceVersion`. Cross-thread timestamps are not totally ordered (discard non-monotonic pairs rather than clamping). `RenderAckPublished` is CPU admission, NOT a GPU fence or physical screen present — never relabel CPU hops as GPU time.
- **Reverse GOP window rationale (ADR 0003)**: reverse GOP windows beat per-step exact seeks, unlimited caches, FFmpeg reverse decode, and offline proxies.
- **Startup negative lessons**: pre-creating the D3D11 device saved ~170 ms; QML precompilation, Controls warmup, and inspector removal showed no stable gain — revisit only with fresh profiler A/B proof.

## Qt / QML & Environment Pitfalls

- **Qt 6.11.1 QML typing (ADR 0006)**: `qt_add_qml_module` + `QML_FOREIGN` triggers MSVC C3246 on `final` controllers; keep generated `.qmltypes` normalized for `qmllint` without compiling generated registrar C++, and do not loosen typed QObject properties back to `var`.
- **Layout & popup traps**: never derive a layout tier from an item's own laid-out `x`/`width` (binding loop); constrain Quick Controls `Menu` `implicitHeight` by window height, not anchor height; keep modal headers outside scroll areas; do not trust two identical reads during a layout/render plateau.
- **Build & runner recovery**:
  - Run `-Fresh` after moving/renaming a checkout; run with `SCCACHE_RECACHE=1` if header-dep tracking reports stale objects.
  - Clone vcpkg in full (never `--filter=blob:none`); if MSVC `1033` resources are missing (VS Installer has no separate MSVC language pack), run `tools/build/InstallMsvcEnglishResources.ps1`.
  - Self-hosted `dvs-gpu` runner must launch via interactive desktop logon (never Windows Service / Session 0), use `DVS_VCPKG_ROOT` (so `msvc-dev-cmd` doesn't overwrite `VCPKG_ROOT`), keep no persistent secrets/certs, and never bypass the ≥120 Hz physical display preflight.
  - H.264 High10 software fallback is diagnostic only and cannot satisfy the `all_d3d11va` release gate.
