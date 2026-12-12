"""Export the pinned branch history as JSON Lines, without changing the checkout."""

import argparse
import json
import subprocess
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
# Each range excludes everything reachable from its base, including merged work.
# Overlapping ranges are intentional. Each commit is emitted once.
RANGES = {
    "upstream": (None, "034e05a79"),
    "main": ("034e05a79", "9dd9337da"),
    "pip-dlssg": ("034e05a79", "9d07d8e4c"),
    "pip-dlssg-review-fixes": ("e013f225d", "d1a7eb4ef"),
    "scope-tests-swr": ("a70658e55", "cdd73a8ef"),
    "pip-scope-profiling": ("514d14498", "2ebce1b11"),
    "bodycam": ("69fa076e2", "7c2088bc5"),
    "pip-scope-optimization": ("16a7b5485", "d023920df"),
    "scope-axis": ("7c2088bc5", "55627a7f7"),
    "quick-wpn-menu": ("69fa076e2", "0c3ccfb9b"),
    "docs/ci-coverage-report": ("eddd7faef", "7613f9352"),
    "docs/hip-scope-reflections": ("eddd7faef", "d2af0c895"),
    "dx12-research": ("9d07d8e4c", "a96bdcd85"),
    "dx12-r4-instrumentation": ("d023920df", "7b50906f0"),
}
LOCAL = {
    "backup/scope-tests-swr-presquash": ("a70658e55", "5e9309408"),
    "harness-orig": ("a7eec5bd5", "7ab973b53"),
    "local/dx12-research": ("a96bdcd85", "7299e2733"),
    "local/dx12-r4-instrumentation": ("7b50906f0", "093fa3200"),
}


def git(*args):
    return subprocess.check_output(["git", *args], cwd=ROOT).decode("utf-8", "replace")


def export(ranges):
    membership = {}
    tips = []
    for name, (base, tip) in ranges.items():
        if base:
            git("merge-base", "--is-ancestor", base, tip)
        revision = f"{base}..{tip}" if base else tip
        tips.append(revision if len(ranges) == 1 else tip)
        for sha in git("rev-list", revision).splitlines():
            membership.setdefault(sha, []).append(name)
    log = git("log", "--reverse", "--topo-order", "--no-show-signature",
              "--format=%H%x00%P%x00%as%x00%s", *tips, "--")
    for line in log.rstrip("\n").split("\n"):
        sha, parents, date, subject = line.split("\0", 3)
        if sha in membership:
            yield dict(commit=sha, parents=parents.split(), author_date=date,
                       ranges=membership.pop(sha), subject=subject)
    if membership:
        raise RuntimeError("Missing commits in Git log")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--local", action="store_true", help="include local-only objects")
    parser.add_argument("--range", dest="name", choices=[*RANGES, *LOCAL])
    args = parser.parse_args()
    selected = dict(RANGES)
    if args.local:
        selected.update(LOCAL)
    if args.name:
        if args.name not in selected:
            parser.error("this range needs --local")
        selected = {args.name: selected[args.name]}
    for record in export(selected):
        print(json.dumps(record))
