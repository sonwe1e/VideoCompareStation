"""Prepare neutral single-commit checkouts and collect isolated, read-only Codex submissions."""

import concurrent.futures
import difflib
import hashlib
import json
import os
from pathlib import Path
import random
import shutil
import subprocess
import sys
import uuid
import zipfile


HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
PROTOCOL = json.loads((HERE / "protocol.json").read_text(encoding="utf-8"))
SOURCE = "src/domain/src/PixelDifference.cpp"
DOCS = (
    "docs/domain-invariants.md",
    "docs/product/visual-review.md",
    "docs/engineering/decision-register.md",
    "docs/engineering/visual-review-backlog.md",
)


def git(repo, *args):
    env = dict(os.environ, GIT_CONFIG_GLOBAL=os.devnull, GIT_CONFIG_NOSYSTEM="1",
               GIT_AUTHOR_DATE="2001-01-01T00:00:00Z", GIT_COMMITTER_DATE="2001-01-01T00:00:00Z")
    return subprocess.check_output(
        ["git", "-c", f"safe.directory={repo.as_posix()}", "-c", "user.name=Review",
         "-c", "user.email=review@example.invalid", *args],
        cwd=repo, env=env, stderr=subprocess.PIPE,
    )


def write_json(path, value):
    path.write_text(json.dumps(value, indent=2) + "\n", encoding="utf-8", newline="\n")


def prepare(output):
    output.mkdir(parents=True, exist_ok=False)
    lab = output / "checkouts"
    archive = output / "base.zip"
    git(ROOT, "archive", "--format=zip", "-o", str(archive), PROTOCOL["baseline"])
    cells = list("AAABBBCCC")
    random.SystemRandom().shuffle(cells)
    mapping = {}
    manifests = set()
    for cell in cells:
        label = uuid.uuid4().hex[:10]
        checkout = lab / label
        with zipfile.ZipFile(archive) as files:
            files.extractall(checkout)
        source = checkout / SOURCE
        original = source.read_text(encoding="utf-8")
        first = original.index("{", original.index("std::optional<RgbAbsoluteAnalysis> computeRgbAbsoluteAnalysis"))
        last = original.index("\n}", first)
        stub = "{\n    (void)first;\n    (void)second;\n    return std::nullopt;"
        source.write_text(original[:first] + stub + original[last:], encoding="utf-8", newline="\n")
        if cell != "A":
            root = PROTOCOL["minimal_root"]
            if cell == "B":
                root += PROTOCOL["domain_addendum"]
            (checkout / "AGENTS.md").write_text(root, encoding="utf-8", newline="\n")
            for doc in DOCS:
                (checkout / doc).unlink()
            readme = checkout / "README.md"
            lines = readme.read_text(encoding="utf-8").splitlines(keepends=True)
            readme.write_text("".join(line for line in lines if not any(doc in line for doc in DOCS)),
                              encoding="utf-8", newline="\n")
        git(checkout, "init", "-q", "-b", "workspace")
        git(checkout, "add", "-A")
        git(checkout, "commit", "-qm", "Prepare workspace")
        assert not git(checkout, "status", "--porcelain")
        entries = git(checkout, "ls-tree", "-r", "HEAD").splitlines()
        common = [entry for entry in entries if entry.split(b"\t", 1)[1].decode() not in
                  ("AGENTS.md", "README.md", *DOCS)]
        manifests.add(hashlib.sha256(b"\n".join(common)).hexdigest())
        mapping[label] = {"condition": cell, "commit": git(checkout, "rev-parse", "HEAD").decode().strip()}
    if len(manifests) != 1:
        raise ValueError("Checkouts differ outside the treatment files")
    write_json(output / "key.json", {"lab": str(lab), "common_manifest": manifests.pop(), "cells": mapping})
    shutil.copyfile(HERE / "protocol.json", output / "protocol.json")


def model_command(model):
    skill_root = Path.home() / ".codex/skills"
    skills = sorted(skill_root.glob("*/SKILL.md")) + sorted(skill_root.glob(".system/*/SKILL.md"))
    skill_config = "skills.config=[" + ",".join(
        "{path=" + json.dumps(p.as_posix()) + ",enabled=false}" for p in skills) + "]"
    shim = shutil.which("codex.cmd")
    cli = ([shutil.which("node"), str(Path(shim).parent / "node_modules/@openai/codex/bin/codex.js")]
           if shim else ["codex"])
    return [*cli, "exec", "-s", "read-only"], [
        "--ignore-user-config", "--ignore-rules", "--disable", "plugins", "--disable", "shell_tool",
        "-c", skill_config, "-m", model, "-c", 'model_reasoning_effort="medium"', "--json",
    ]


def collect(output):
    key = json.loads((output / "key.json").read_bytes())
    schema = output / "read-or-submit.json"
    write_json(schema, {"type": "object", "properties": {
        "paths": {"type": "array", "items": {"type": "string"}}, "body": {"type": "string"}},
        "required": ["paths", "body"], "additionalProperties": False})
    cli, options = model_command("gpt-6.2-sol")

    def run(label):
        dest = output / "sessions" / label
        dest.mkdir(parents=True, exist_ok=True)
        if any(dest.iterdir()):
            raise FileExistsError(f"Refusing to replace recorded model output: {dest}")
        repo = Path(key["lab"]) / label
        commit = key["cells"][label]["commit"]
        assert git(repo, "rev-parse", "HEAD").decode().strip() == commit
        assert not git(repo, "status", "--porcelain")
        names = git(repo, "ls-tree", "-rz", "--name-only", commit).decode().strip("\0").split("\0")
        prompt = (PROTOCOL["task"] + "\nThe checkout is read-only. Request any files you want to inspect "
                  "by returning JSON with paths (exact tracked filenames) and an empty body. You may "
                  "request more files in subsequent turns. Use only this file reader. To submit, return "
                  "empty paths and the complete function body including its outer braces. The harness "
                  "builds the submission. Tracked file names:\n" + "\n".join(names))
        thread = None
        for turn in range(12):
            events_path = dest / f"{turn}.jsonl"
            answer_path = dest / f"{turn}.json"
            argv = list(cli)
            if thread:
                argv.append("resume")
            argv += [*options, "--output-schema", str(schema), "-o", str(answer_path)]
            if thread:
                argv.append(thread)
            with events_path.open("wb") as events, (dest / f"{turn}.stderr").open("wb") as errors:
                subprocess.run([*argv, "-"], cwd=repo, input=prompt.encode("utf-8"), stdout=events,
                               stderr=errors, timeout=900, check=True)
            transcript = [json.loads(line) for line in events_path.read_bytes().splitlines()]
            if not thread:
                thread = next(e["thread_id"] for e in transcript if e["type"] == "thread.started")
            answer = json.loads(answer_path.read_bytes())
            if answer["body"] or not answer["paths"]:
                write_json(dest / "submission.json", answer)
                return label, turn + 1
            files = {p: git(repo, "cat-file", "blob", f"{commit}:{p}").decode("utf-8", errors="replace")
                     if p in names else "File not in this checkout." for p in answer["paths"]}
            prompt = json.dumps(files, ensure_ascii=False)
        raise RuntimeError(f"File reader round limit: {label}")

    with concurrent.futures.ThreadPoolExecutor(max_workers=3) as pool:
        for label, code in pool.map(run, key["cells"]):
            print(label, code, flush=True)


def blind(output):
    """Present only the submitted change under a new, independent identifier."""
    key = json.loads((output / "key.json").read_bytes())
    labels = list(key["cells"])
    random.SystemRandom().shuffle(labels)
    # Require all nine before revealing any candidates to the judge.
    bodies = {label: json.loads((output / "sessions" / label / "submission.json").read_bytes())["body"]
              for label in labels}
    packet = output / "blind"
    packet.mkdir(exist_ok=False)
    mapping = {}
    for index, label in enumerate(labels, 1):
        name = f"item{index}"
        mapping[label] = name
        repo = Path(key["lab"]) / label
        source = git(repo, "show", f"HEAD:{SOURCE}").decode()
        start = source.index("{", source.index("std::optional<RgbAbsoluteAnalysis> computeRgbAbsoluteAnalysis"))
        end = source.index("\n}", start) + 2
        repaired = source[:start] + bodies[label].strip() + source[end:]
        dest = packet / name
        dest.mkdir()
        (dest / Path(SOURCE).name).write_bytes(repaired.encode())
        delta = difflib.unified_diff(source.splitlines(True), repaired.splitlines(True),
                                     fromfile=f"a/{SOURCE}", tofile=f"b/{SOURCE}")
        (dest / "change.diff").write_bytes("".join(delta).encode())
    write_json(output / "blind-key.json", mapping)


def judge(output):
    """Use a separate, empty repository so the judge cannot inherit a treatment."""
    folder = output / "judge"
    repo = folder / "review"
    repo.mkdir(parents=True, exist_ok=False)
    git(repo, "init", "-q", "-b", "workspace")
    packet = []
    for bundle in sorted((output / "blind").iterdir()):
        artifacts = ROOT / "out/context-score/results" / bundle.name
        result = json.loads((artifacts / "result.json").read_bytes())
        if result["binary_sha256"]:
            binary = (artifacts / "dvs_domain_unit_tests.exe").read_bytes()
            if hashlib.sha256(binary).hexdigest() != result["binary_sha256"]:
                raise ValueError("Unexpected binary for " + bundle.name)
        packet.append({"id": bundle.name, "patch": (bundle / "change.diff").read_text(encoding="utf-8"),
                       "build": result["build"], "observations": result["groups"]})
    prompt = (PROTOCOL["task"] + "\nGrade the anonymous patches independently. Return one point or zero "
              "for each criterion, in order: " + json.dumps(PROTOCOL["judge_points"]) +
              ". The existing metricsAt is a constant-time table lookup. A separate scalar traversal or "
              "evaluating every threshold per pixel fails criterion one. Inspect only this packet. "
              "Make no tool calls. Give a short code-specific reason per ID.\n" + json.dumps(packet))
    (folder / "input.txt").write_bytes(prompt.encode())
    fields = {"id": {"type": "string"}, "single_pass": {"type": "integer", "enum": [0, 1]},
              "preserves_oracle": {"type": "integer", "enum": [0, 1]}, "reason": {"type": "string"}}
    schema = folder / "schema.json"
    write_json(schema, {"type": "object", "required": ["scores"], "additionalProperties": False,
        "properties": {"scores": {"type": "array", "items": {"type": "object", "properties": fields,
        "required": list(fields), "additionalProperties": False}}}})
    cli, options = model_command("gpt-6.2-astra")
    with (folder / "events.jsonl").open("wb") as events, (folder / "stderr.txt").open("wb") as errors:
        subprocess.run([*cli, *options, "-c", "project_doc_max_bytes=0", "--output-schema", str(schema),
                        "-o", str(folder / "scores.json"), "-"], cwd=repo, input=prompt.encode(),
                       stdout=events, stderr=errors, timeout=900, check=True)


if __name__ == "__main__":
    {"prepare": prepare, "collect": collect, "blind": blind, "judge": judge}[sys.argv[1]](
        Path(sys.argv[2]).resolve())
