#!/usr/bin/env python3
"""Counts recurring design problems and fails when one of them grows.

    check_code_debt.py [root]                compare with tools/code_debt_baseline.json
    check_code_debt.py [root] --list DEBT    print every line that counts
    check_code_debt.py [root] --update       record the current numbers
"""
import argparse
import json
import re
from pathlib import Path

GAMEPLAY = ("client/features/", "client/systems/", "world/")

DEBTS = {
    "edition_checks": (
        r"gameEdition\(\)|\bIsJava\w*\(\)|Connection\(\)\.Protocol\(\) *[=!<>]=? *[1-9]|\bjavaEdition\b|\bjavaKind\b",
        "Choose the edition once, at connection.", ("",)),
    "hud_reads_in_gameplay": (
        r"\bhudState\.", "Read the session or the actor. The HUD only displays.", GAMEPLAY),
    "item_name_checks": (
        r'[=!]= *"minecraft:', "Put the property in the item or block definition.", ("",)),
    "environment_reads": (
        r"\b(?:PERLIN_ENV\w*|getenv)\(", "Use an option, a test or a profile setting.", ("",)),
    "locks_and_atomics": (
        r"std::(?:recursive_|shared_|timed_)*mutex\b(?!>)|std::atomic\b",
        "Needed only when two threads can touch the data at the same time.", ("",)),
    "singleton_calls": (
        r"\b[A-Z]\w*(?:::\w+)*::Instance\(\)", "Pass the dependency in.", ("",)),
}


PROGRAMS = ("src", "perlite/src")


def matches(root, program, pattern, scopes):
    src = root / program
    for path in sorted(src.rglob("*")):
        rel = path.relative_to(src).as_posix()
        if path.suffix not in {".cpp", ".hpp", ".inc", ".mm"} or "selftest" in rel.lower():
            continue
        if not rel.startswith(scopes):
            continue
        for number, line in enumerate(path.read_text(errors="ignore").splitlines(), 1):
            for _ in re.finditer(pattern, line):
                yield f"{program}/{rel}:{number}: {line.strip()}"


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("root", nargs="?", default=".", type=Path)
    parser.add_argument("--list", choices=DEBTS)
    parser.add_argument("--update", action="store_true")
    args = parser.parse_args()

    if args.list:
        pattern, _, scopes = DEBTS[args.list]
        for program in PROGRAMS:
            print(*matches(args.root, program, pattern, scopes), sep="\n")
        return 0

    baseline_path = args.root / "tools" / "code_debt_baseline.json"
    counts = {program: {name: sum(1 for _ in matches(args.root, program, pattern, scopes))
                        for name, (pattern, _, scopes) in DEBTS.items()}
              for program in PROGRAMS}
    if args.update:
        baseline_path.write_text(json.dumps(counts, indent=2) + "\n")
        return 0

    baseline = json.loads(baseline_path.read_text())
    grown = 0
    for program, numbers in counts.items():
        print(program)
        for name, count in numbers.items():
            change = count - baseline[program][name]
            print(f"{'FAIL' if change > 0 else 'ok  '} {name}: {count} ({change:+})")
            if change > 0:
                print(f"     {DEBTS[name][1]} Find the lines with --list {name}.")
                grown += 1
            elif change < 0:
                print("     Record the improvement with --update.")
    return 1 if grown else 0


if __name__ == "__main__":
    raise SystemExit(main())
