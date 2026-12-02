#!/usr/bin/env python3
"""Compares a pull request's benchmark with its base branch's, both run on the
same runner (see .github/workflows/perf.yml).

Usage: compare_bench.py THRESHOLD BASE_JSON... -- HEAD_JSON...

Each JSON file is perf_bench's github-action-benchmark output. Every run of a
side is reduced to its fastest result per metric (the least disturbed by other
work on the machine), and the PR fails when a timing is more than THRESHOLD
times its base. Writes a table to $GITHUB_STEP_SUMMARY when it is set.
"""
import json
import os
import sys

TIMED = ("processBlock", "processBlock (sampled)")   # ns/block; the % load is derived from the first


def result_file(name):
    """The benchmark results are written by the workflow into its working
    directory, and only those are read: `name` must be one of the .json files
    listed there, and the file opened is the listed entry, never a path taken
    from the command line."""
    for entry in os.listdir(os.getcwd()):
        if entry == name and entry.endswith(".json"):
            return os.path.join(os.getcwd(), entry)
    raise SystemExit(f"error: {name!r} is not a .json file in the working directory")


def fastest(paths):
    best = {}
    for path in paths:
        with open(result_file(path), encoding="utf-8") as f:
            for entry in json.load(f):
                if entry["name"] in TIMED:
                    best[entry["name"]] = min(best.get(entry["name"], float("inf")), float(entry["value"]))
    return best


def main(argv):
    threshold = float(argv[1])
    split = argv.index("--")
    base, head = fastest(argv[2:split]), fastest(argv[split + 1:])

    rows = ["| Benchmark | Base | This PR | Ratio |", "|-|-|-|-|"]
    failed = []
    for name in TIMED:
        if name not in base or name not in head:
            continue
        ratio = head[name] / base[name]
        mark = " :x:" if ratio > threshold else ""
        rows.append(f"| `{name}` | {base[name]:.0f} ns | {head[name]:.0f} ns | {ratio:.2f}{mark} |")
        if ratio > threshold:
            failed.append(f"{name}: {ratio:.2f}x the base (limit {threshold:.2f}x)")

    title = "### Zanders Piano DSP: this PR against its base, on the same runner"
    report = "\n".join([title, "", *rows, ""])
    print(report)
    if os.environ.get("GITHUB_STEP_SUMMARY"):
        with open(os.environ["GITHUB_STEP_SUMMARY"], "a", encoding="utf-8") as f:
            f.write(report + "\n")

    for message in failed:
        print(f"::error::Performance regression: {message}")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
