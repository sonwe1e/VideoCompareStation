# Repository Guidelines

CompareStation is a silent Windows visual review and quality comparison tool for video and still images (audio and subtitles are out of scope).

## Start & Truth Discipline

- Check `git status --short`, `HEAD`, and current code before treating an issue as open or fixed.
- Read [domain invariants](docs/domain-invariants.md), [product intent](docs/product/visual-review.md), [decision register](docs/engineering/decision-register.md), and [backlog](docs/engineering/visual-review-backlog.md) only for product/domain judgment calls not expressible in code.
- Architecture boundaries, naming, formatting, header isolation, extension sync, popup Escape policy, trace max-kind sync, and runtime payload gates are mechanically enforced by CMake (`cmake/Architecture.cmake`), `/WX`, `clang-format`, `clang-tidy`, `qmllint`, `tools/quality/check-code-contracts.ps1`, and CTest (`quality.*`). Do not restate enforced rules in docs.

## Build, Test & Validation Policy

- Always run local configure, build, format, lint, and test commands through `pwsh tools/build/build.ps1` (never raw Ninja/CMake/PATH). Examples:
  - `pwsh tools/build/build.ps1 -Preset core-dev -Test`
  - `pwsh tools/build/build.ps1 -Preset dev -Test -TestRegex '<regex>'`
  - `pwsh tools/build/build.ps1 -Preset dev -Target format-check-changed`
  - `pwsh tools/build/build.ps1 -Preset dev -Target lint-changed`
  - `pwsh tools/quality/run-gates.ps1 -SkipWitness`
- Choose validation scope from changed behavior and callers, not line count. Shared contracts, broad cross-layer changes, build/toolchain edits, unclear impact, and release candidates require the full affected suite and format/lint gates once stabilized; `-TestGroup` is a starting point, not automatic impact analysis (add `-FullMatrix` for style/layout/popup/DPI changes).
- Never report throttled local FPS as hardware performance, and never report a subset pass as a full pass.
- After a failure, rerun the failing scope first. Diagnose prolonged silent checks by live CPU/IO deltas, not stale logs.

## Engineering & Evidence Invariants

- Never block GUI/render threads, publish partial frame sets, or omit session/epoch/generation/request identity on async work.
- Preserve approved tests and performance gates; fix product behavior rather than workarounds.
- An assertion is coverage only if it can detect broken behavior. Attach targeted mutation evidence per changed critical behavior (async identity, complete frame sets, timing, cache limits, data integrity).
- Read an artifact back before consuming or publishing it (scratch/package paths can hold older copies).
- Automatic Qt deployment is not approval to expand the release ZIP; justify every added runtime file against the preceding release and verify unpacked ZIPs in a clean Windows environment.
- Use Conventional Commits subjects.
