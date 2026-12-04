"""Verify the reader rounds against Codex rollouts. Output only receipts and tracked paths."""

from collections import Counter, defaultdict
import csv
import hashlib
import json
from pathlib import Path
import re
import sys
import uuid
import xml.etree.ElementTree as ET

from trials import HERE, git


def require(value, reason):
    if not value:
        raise ValueError(reason)


def digest(value):
    data = value if isinstance(value, bytes) else value.encode("utf-8")
    return hashlib.sha256(data).hexdigest()


def events(path):
    return [json.loads(line) for line in path.read_bytes().splitlines()]


def content(message):
    return [part["text"] for part in message["content"]]


def audit_run(folder, repo, task, store, host):
    rounds = sorted(folder.glob("[0-9]*.jsonl"), key=lambda path: int(path.stem))
    transcripts = [events(path) for path in rounds]
    thread = transcripts[0][0]["thread_id"]
    require(str(uuid.UUID(thread)) == thread, "invalid thread identifier")
    matches = list(store.rglob(f"rollout-*-{thread}.jsonl"))
    require(len(matches) == 1, "missing or ambiguous rollout")
    raw = matches[0].read_bytes()
    rows = [json.loads(line) for line in raw.splitlines()]
    meta, = [e["payload"] for e in rows if e["type"] == "session_meta"]
    require(meta["id"] == thread and Path(meta["cwd"]) == repo and
            list(map(Path, meta["runtime_workspace_roots"])) == [repo], "wrong checkout")
    commit = meta["git"]["commit_hash"]
    require(git(repo, "rev-parse", "HEAD").decode().strip() == commit, "revision changed")
    names = git(repo, "ls-tree", "-rz", "--name-only", commit).decode().rstrip("\0").split("\0")
    agents = git(repo, "cat-file", "blob", commit + ":AGENTS.md").decode()
    combined = host.rstrip() + "\n\n--- project-doc ---\n\n" + agents
    startup = f"# AGENTS.md instructions for {repo}\n\n<INSTRUCTIONS>\n{combined}\n</INSTRUCTIONS>"
    states = [e["payload"]["state"] for e in rows if e["type"] == "world_state"]
    require(len(states) == 1 and states[0]["agents_md"]["text"] == combined and
            Path(states[0]["agents_md"]["directory"]) == repo, "world state root mismatch")
    response = [e["payload"] for e in rows if e["type"] == "response_item"]
    require(all(p["type"] in ("message", "reasoning", "additional_tools") for p in response),
            "unexpected response item or tool call")
    require(not any(e["type"] == "compacted" for e in rows), "conversation was compacted")
    require(all(e["payload"]["item"]["type"] in ("UserMessage", "AgentMessage", "Reasoning")
                for e in rows if e["type"] == "event_msg" and e["payload"]["type"] == "item_completed"),
            "unexpected recorded tool or item")
    messages = [p for p in response if p["type"] == "message"]
    require(all(p["role"] in ("user", "assistant", "developer") for p in messages),
            "unexpected message role")
    developer = [t for p in messages if p["role"] == "developer" for t in content(p)]
    host_text = "\n".join([meta["base_instructions"]["text"], *developer, host])
    require(not re.search(r"PixelDifference|computeRgbAbsolute|RGBA8|BT[.]?709|0\.2126",
                          host_text, re.IGNORECASE), "domain-specific content in host instructions")
    require(not re.search(r"^\s*- .*\(file: .*?SKILL\.md\)|<skills_instructions>|"
                          r"^#{1,4} (?:Available skills|Skill roots)\s*$",
                          host_text, re.MULTILINE | re.IGNORECASE), "skill listing in host instructions")
    catalogs = [p["tools"] for p in response if p["type"] == "additional_tools"]
    common_host = digest(json.dumps([meta["base_instructions"]["text"], developer, catalogs, host],
                                    sort_keys=True))
    turns = [p for p in messages if p["role"] != "developer"]
    require(len(turns) == 1 + 2 * len(rounds), "unexpected user or assistant message")
    initial, env = content(turns[0])
    require(turns[0]["role"] == "user" and initial == startup, "startup injection differs")
    xml = ET.fromstring(env)
    require(xml.tag == "environment_context" and Path(xml.findtext("cwd")) == repo and
            [Path(n.text) for n in xml.findall("filesystem/workspace_roots/root")] == [repo],
            "unexpected environment roots")
    env_sha = digest(env.replace(str(repo), "<repo>"))
    contexts = [e["payload"] for e in rows if e["type"] == "turn_context"]
    require(len(contexts) == len(rounds) and all(
        p["model"] == "gpt-6.2-sol" and p["effort"] == "medium" and
        Path(p["cwd"]) == repo and p["sandbox_policy"]["type"] == "read-only" for p in contexts),
        "wrong model, checkout or sandbox")
    prompt = (task + "\nThe checkout is read-only. Request any files you want to inspect "
              "by returning JSON with paths (exact tracked filenames) and an empty body. You may "
              "request more files in subsequent turns. Use only this file reader. To submit, return "
              "empty paths and the complete function body including its outer braces. The harness "
              "builds the submission. Tracked file names:\n" + "\n".join(names))
    receipts, delivered, missing = [], [], []
    usage = Counter()
    for i, stream in enumerate(transcripts):
        require(rounds[i].stem == str(i) and [e["type"] for e in stream] == [
            "thread.started", "turn.started", "item.completed", "turn.completed"] and
            stream[0]["thread_id"] == thread and stream[2]["item"]["type"] == "agent_message",
            "non-reader action, thread switch or incomplete round")
        inp, out = turns[1 + i * 2:3 + i * 2]
        require(inp["role"] == "user" and content(inp) == [prompt], "unexpected input or file bytes")
        answer = json.loads((folder / f"{i}.json").read_bytes())
        require(out["role"] == "assistant" and len(content(out)) == 1 and
                json.loads(content(out)[0]) == json.loads(stream[2]["item"]["text"]) == answer,
                "answer differs across CLI, rollout and harness")
        usage.update(stream[-1]["usage"])
        receipts.append(digest(prompt))
        if i == len(transcripts) - 1:
            require(answer["body"] and answer["paths"] == [] and
                    answer == json.loads((folder / "submission.json").read_bytes()),
                    "missing or changed final submission")
        else:
            require(answer["paths"] and not answer["body"], "ambiguous read request")
            files = {}
            for path in answer["paths"]:
                if path in names:
                    files[path] = git(repo, "cat-file", "blob", f"{commit}:{path}").decode(
                        "utf-8", errors="replace")
                    delivered.append(path)
                else:
                    files[path] = "File not in this checkout."
                    missing.append(path)
            prompt = json.dumps(files, ensure_ascii=False)
    require(not any(Path(p).name.casefold() == "skill.md" for p in delivered), "skill contents delivered")
    return ({"run": folder.name, "rollout_sha256": digest(raw), "root_sha256": digest(agents),
             "submitted_body_sha256": digest(answer["body"]),
             "input_sha256_by_turn": receipts, "delivered": delivered,
             "missing_request_sha256": [digest(p) for p in missing], "usage": dict(usage)},
            names, common_host, env_sha, thread)


def main(experiment, report):
    protocol = json.loads((experiment / "protocol.json").read_bytes())
    home = Path.home() / ".codex"
    host = (home / "AGENTS.md").read_text(encoding="utf-8")
    runs, signatures, environments, threads = [], set(), set(), set()
    available, opened = Counter(), Counter()
    for folder in sorted((experiment / "sessions").iterdir()):
        try:
            receipt, names, common, env, thread = audit_run(
                folder, experiment / "checkouts" / folder.name, protocol["task"],
                home / "sessions", host)
        except Exception as error:
            raise RuntimeError(f"audit failed for {folder.name}") from error
        runs.append(receipt)
        signatures.add(common)
        environments.add(env)
        threads.add(thread)
        available.update(names)
        opened.update(set(receipt["delivered"]))
    require(len(runs) == len(threads) == 9 and len(signatures) == len(environments) == 1,
            "incomplete, shared threads or inconsistent host context")
    with (HERE / "files.tsv").open(encoding="utf-8", newline="") as f:
        inventory = list(csv.DictReader(f, delimiter="\t"))
    groups = defaultdict(list)
    for f in inventory:
        p = f["path"]
        if f["audience_or_use"] not in ("machine-consumed style rules", "visual evidence"):
            groups[available[p], opened[p], 9 if p == "AGENTS.md" else 0].append(p)
    result = {
        "common_host_message_and_tools_sha256": signatures.pop(),
        "normalized_environment_sha256": environments.pop(),
        "global_machine_guide_bytes": len(host.rstrip().encode()),
        "global_machine_guide_sha256": digest(host.rstrip()),
        "host_skill_catalog_entries": 0, "skill_file_bodies_read": 0, "observed_tool_calls": 0,
        "documents": [{"runs_available": a, "runs_read": r, "runs_injected": i, "paths": paths}
                      for (a, r, i), paths in groups.items()],
        "runs": runs,
    }
    report.write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8", newline="\n")


if __name__ == "__main__":
    main(Path(sys.argv[1]).resolve(), Path(sys.argv[2]))
