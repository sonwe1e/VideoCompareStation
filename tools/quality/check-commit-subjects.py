"""Check the non-merge commits introduced into a reviewed branch."""

import os
import re
import subprocess
import sys


def main(base, head):
    if not all(re.fullmatch(r"[0-9a-f]{40}", sha) for sha in (base, head)):
        raise ValueError("Expected the full base and head commit IDs")

    revisions = [f"{base}..{head}"]
    if base == "0" * 40:  # Branch created by this push.
        branch = os.environ["GITHUB_REF_NAME"]
        revisions = [head, "--not", "--exclude=origin/HEAD", f"--exclude=origin/{branch}",
                     "--remotes=origin"]
    records = subprocess.check_output(
        ["git", "log", "-z", "--no-merges", "--format=%h%x09%s", *revisions, "--"],
        encoding="utf-8", errors="replace",
    )
    invalid = False
    for record in records.split("\0")[:-1]:
        commit, subject = record.split("\t", 1)
        if not re.fullmatch(r"[A-Za-z][\w-]*(?:\([^()\s][^()]*\))?!?: \S.*", subject):
            print(f"{commit}: expected a Conventional Commits subject, got {ascii(subject)}")
            invalid = True
    return int(invalid)


if __name__ == "__main__":
    sys.exit(main(*sys.argv[1:]))
