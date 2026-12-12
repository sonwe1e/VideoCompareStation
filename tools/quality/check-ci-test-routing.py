"""Verify the real CTest inventory and preserve hardware cases in the manual preset."""

import argparse
from collections import Counter
import json
import subprocess


HARDWARE = {
    "platform.GpuTransferActorTests.PublishesDecoderOwnedNv12ArraySlicesWithoutACopy",
    "platform.GpuTransferActorTests.HardwareOnlySetPublishesWithoutAnImmediateContextFlush",
    "platform.GpuTransferActorTests.ProbePixelReadsNv12ArraySliceVisibleRegionCodeValues",
    "platform.GpuTransferActorTests.ProbePixelReadsP010ArraySliceTenBitCodeValues",
    "media.SoftwareDecoderHardwareTests.RetainsNv12AndP010D3d11VaSurfacesOnTheSharedDevice",
}

MANUAL = {
    "hardware": "hardware-d3d11",
    "performance": "performance-d3d11",
    "packaged": "packaged-smoke",
    "soak": "shutdown-soak",
}
# Both desktop builds must exercise these modules, even when test discovery loses a whole target.
SOFTWARE_MODULES = {
    "domain", "application", "presentation_contract", "ui_qml", "media_ffmpeg",
    "platform_windows", "persistence_json", "shell_windows", "app",
}


def unique(route, names):
    counts = Counter(names)
    duplicates = sorted(name for name, count in counts.items() if count > 1)
    if duplicates:
        raise ValueError(f"{route} duplicates: {duplicates[:8]}")
    return set(counts)


def validate(inventory, selected):
    unique("inventory", (t["name"] for t in inventory))
    expected = {key: set() for key in ("software", *MANUAL)}
    modules = set()
    for test in inventory:
        labels = set(test["labels"])
        routes = labels.intersection(MANUAL)
        if not routes:
            modules.update(labels)
        for key in routes or {"software"}:
            expected[key].add(test["name"])

    if missing := SOFTWARE_MODULES - modules:
        raise ValueError(f"Missing software modules: {sorted(missing)}")
    if missing := HARDWARE - expected["hardware"]:
        raise ValueError(f"Missing required hardware cases: {sorted(missing)}")
    for route, names in expected.items():
        if not names:
            raise ValueError(f"No tests registered for {route}")
        actual = unique(route, selected[route])
        if actual != names:
            raise ValueError(f"{route} routing: missing={sorted(names - actual)[:8]}, "
                             f"unexpected={sorted(actual - names)[:8]}")


def read_tests(*arguments):
    result = subprocess.run(["ctest", *arguments, "--show-only=json-v1"],
                            check=True, capture_output=True, text=True, encoding="utf-8")
    tests = []
    for test in json.loads(result.stdout)["tests"]:
        properties = {p["name"]: p["value"] for p in test.get("properties", [])}
        if properties.get("DISABLED") or not test.get("command"):
            raise ValueError(f"Disabled or missing command: {test['name']}")
        tests.append({"name": test["name"], "labels": properties.get("LABELS", [])})
    return tests


def self_test():
    software = sorted(SOFTWARE_MODULES)
    hardware = sorted(HARDWARE)
    inventory = ([{"name": name, "labels": [name]} for name in software] +
                 [{"name": name, "labels": ["hardware"]} for name in hardware] +
                 [{"name": name, "labels": [name]} for name in ("performance", "packaged", "soak")])
    selected = dict(software=software, hardware=hardware, performance=["performance"],
                    packaged=["packaged"], soak=["soak"])
    validate(inventory, selected)
    validate(inventory + [{"name": "new", "labels": ["domain"]}],
             dict(selected, software=software + ["new"]))

    def reject(reason, items=inventory, **changes):
        try:
            validate(items, {**selected, **changes})
        except ValueError as error:
            if str(error).startswith(reason):
                return
            raise
        raise AssertionError(f"Accepted invalid routing: {reason}")

    reject("inventory duplicates", inventory + inventory[:1])
    reject("Missing software modules", inventory[1:], software=software[1:])
    reject("Missing required hardware cases",
           [t for t in inventory if t["name"] != hardware[0]], hardware=hardware[1:])
    reject("software routing", software=software[:-1] + hardware[:1])
    reject("software duplicates", software=software + software[:1])
    reject("hardware duplicates", hardware=hardware + hardware[:1])
    reject("No tests registered for soak", inventory[:-1], soak=[])
    for label in MANUAL:
        reject(f"{label} routing", **{label: []})
    print("CTest routing self-test passed.")


def main():
    parser = argparse.ArgumentParser()
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--preset", choices=("dev", "release"))
    mode.add_argument("--self-test", action="store_true")
    args = parser.parse_args()
    if args.self_test:
        self_test()
        return
    directory = f"out/build/{args.preset}"
    inventory = read_tests("--test-dir", directory)
    # Read the software preset exactly as CI invokes it. Manual presets normally point
    # at release, so project their filters onto the build under review.
    selected = {"software": [t["name"] for t in read_tests("--preset", args.preset)]}
    selected.update({
        route: [t["name"] for t in read_tests("--preset", preset, "--test-dir", directory)]
        for route, preset in MANUAL.items()
    })
    validate(inventory, selected)
    counts = ", ".join(f"{key}={len(names)}" for key, names in selected.items())
    print(f"CTest routing passed: {len(inventory)} registered, {counts}.")


if __name__ == "__main__":
    main()
