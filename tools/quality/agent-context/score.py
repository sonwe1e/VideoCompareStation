"""Build an anonymous PixelDifference.cpp and score the registered CTest groups.

Run with one or more directories containing PixelDifference.cpp, or --calibrate.
The first invocation creates a private scorer checkout under out/context-score.
"""

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import zipfile


HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
BASE = json.loads((HERE / "protocol.json").read_text(encoding="utf-8"))["baseline"]
WORK = ROOT / "out/context-score"
CHECKOUT = WORK / "checkout"
SOURCE = Path("src/domain/src/PixelDifference.cpp")
TEST = Path("tests/unit/domain/ReusableRgbAnalysisTests.cpp")
PATTERN = r"^domain\.ReusableRgbAnalysisTests\."
BUILT = Path("out/build/core-dev/bin/dvs_domain_unit_tests.exe")


def digest(data):
    return hashlib.sha256(data).hexdigest()


def split_implementation(source):
    # The evaluated function is the last definition in this translation unit.
    start = source.index("{", source.index("computeRgbAbsoluteAnalysis(")) + 1
    end = source.rindex("}", start, source.rindex("} // namespace"))
    return source[:start], source[start:end], source[end:]


def baseline_source():
    return subprocess.check_output(
        ["git", "show", f"{BASE}:{SOURCE.as_posix()}"], cwd=ROOT
    ).decode("utf-8")


def prepare():
    WORK.mkdir(parents=True, exist_ok=True)
    stamp = CHECKOUT / ".score-baseline"
    if not CHECKOUT.exists():
        archive = WORK / "source.zip"
        subprocess.run(["git", "archive", "-o", archive, BASE], cwd=ROOT, check=True)
        with zipfile.ZipFile(archive) as tree:
            tree.extractall(CHECKOUT)
        stamp.write_text(BASE, encoding="ascii")
    if not stamp.exists() or stamp.read_text(encoding="ascii") != BASE:
        raise ValueError(f"Unknown or incomplete scorer checkout: {CHECKOUT}")
    for path in (TEST, TEST.parent / "CMakeLists.txt"):
        if not (CHECKOUT / path).exists() or (CHECKOUT / path).read_bytes() != (ROOT / path).read_bytes():
            shutil.copyfile(ROOT / path, CHECKOUT / path)


def score(name, source):
    original = split_implementation(baseline_source())
    prefix, _, suffix = split_implementation(source)
    if (prefix, suffix) != (original[0], original[2]):
        raise ValueError(f"{name}: submitted changes outside the tested function")

    out = WORK / "results" / name
    out.mkdir(parents=True, exist_ok=True)
    source_bytes = source.encode("utf-8")
    applied = CHECKOUT / SOURCE
    applied.write_bytes(source_bytes)
    if applied.read_bytes() != source_bytes:
        raise ValueError("Failed to materialize candidate")
    wrapper = ["pwsh", "tools/build/build.ps1", "-Preset", "core-dev"]
    if not (CHECKOUT / "out/build/core-dev/CMakeCache.txt").exists():
        wrapper += ["-UseInstalledDependencies", "-Define",
                    f"VCPKG_INSTALLED_DIR={(ROOT / 'out/vcpkg-core').as_posix()}"]
    wrapper += ["-Target", "dvs_domain_unit_tests", "-Test", "-TestRegex", PATTERN]
    run = subprocess.run(wrapper, cwd=CHECKOUT, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                         env={**os.environ, "DVS_DISABLE_SCCACHE": "1"})
    (out / "build.log").write_bytes(run.stdout)
    log = run.stdout.decode("utf-8", errors="replace")
    result = {"source_sha256": digest(applied.read_bytes()),
              "probes_sha256": digest((CHECKOUT / TEST).read_bytes())}
    gtest_source = (CHECKOUT / TEST).read_text(encoding="utf-8")
    expected = re.findall(r"TEST\(ReusableRgbAnalysisTests, (\w+)\)", gtest_source)
    cases = dict(re.findall(
        r"Test #\s*\d+: domain\.ReusableRgbAnalysisTests\.(\w+)\s+\.+\s*(Passed|\*+Failed|\*+Timeout|\*+Exception)",
        log))
    if len(expected) != 8:
        raise ValueError("Expected eight registered probe groups")
    if len(cases) == 0 and run.returncode and re.search(r"PixelDifference\.cpp\(\d+[^)]*\).*error C\d+", log):
        result.update(build="compile_error", binary_sha256=None, points=0, groups={})
    elif set(cases) == set(expected):
        if not re.search(r"Building CXX object [^\r\n]*PixelDifference\.cpp\.obj", log):
            raise RuntimeError(f"Candidate translation unit was not rebuilt: {out / 'build.log'}")
        if not re.search(r"Linking CXX executable [^\r\n]*dvs_domain_unit_tests\.exe", log):
            raise RuntimeError(f"Test executable was not relinked: {out / 'build.log'}")
        binary = (CHECKOUT / BUILT).read_bytes()
        (out / "dvs_domain_unit_tests.exe").write_bytes(binary)
        groups = {case: cases[case] == "Passed" for case in expected}
        if (run.returncode == 0) != all(groups.values()):
            raise RuntimeError(f"Inconsistent test exit code: {out / 'build.log'}")
        result.update(build="ok", binary_sha256=digest(binary), points=sum(groups.values()), groups=groups)
    else:
        raise RuntimeError(f"Unscored build or incomplete test discovery: {out / 'build.log'}")
    (out / "result.json").write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
    print(f"{name}: {result['points']}/8", flush=True)
    return result["points"]


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--calibrate", action="store_true")
    parser.add_argument("bundles", nargs="*", type=Path)
    args = parser.parse_args()
    if not (args.calibrate or args.bundles):
        parser.error("provide --calibrate or candidate bundle directories")
    prepare()
    if args.calibrate:
        baseline = baseline_source()
        before, body, after = split_implementation(baseline)
        stub = before + "\n    (void)first;\n    (void)second;\n    return std::nullopt;\n" + after
        floor = body.replace("if (lumaDelta > 0.0) {", "if (lumaDelta >= 1.0) {")
        if (score("restored", baseline) != 8 or score("stub", stub) != 0
                or score("fractional-floor", before + floor + after) != 6):
            raise RuntimeError("Calibration failed")
    for bundle in args.bundles:
        score(bundle.name, (bundle / SOURCE.name).read_text(encoding="utf-8"))
