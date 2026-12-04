# Licenses

This directory holds the reviewed third-party notice index (`THIRD_PARTY_NOTICES.md`) for
dependencies shipped in the CompareStation release package. Packaging also installs the exact
vcpkg copyright files (`cmake/Install.cmake`), verifies required FFmpeg/Qt runtime payload and
notice files (`cmake/VerifyPackageStage.cmake`), and checks dependency versions against
`vcpkg.json` (`tools/quality/check-code-contracts.ps1`, `tools/quality/check-vcpkg-baseline.ps1`).
