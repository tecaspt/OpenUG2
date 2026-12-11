#!/usr/bin/env python3
"""Audit every `path:line` citation in the parity docs against the tree.

Checks, for each citation of the form `src/foo.c:123` or `src/foo.c:123-130`:
  1. the file exists;
  2. the range is inside the file;
  3. an identifier quoted near the citation in the prose actually appears in
     that range (catches a citation that points at the *wrong* code, which a
     pure EOF check cannot see).

A citation is only as good as the line it names, and this file's own history
contains citations that were never opened. Run it before committing a docs
change:  python3 tools/parity_cite_audit.py

Exit 0 = clean; exit 1 = problems printed one per line.
"""
import os
import re
import subprocess
import sys

DOCS = ("docs/parity/UPSTREAM-BUGS.md", "docs/parity/RETAIL-VERSION.md")
# the form this file actually uses: `src/main.c:123` or `src/main.c:123-130`, inside one span of backticks
CITE = re.compile(r"`((?:src|tools)/[\w./+-]+\.(?:c|h|frag|py)):(\d+)(?:-(\d+))?`")
IDENT = re.compile(r"[A-Za-z_][A-Za-z0-9_]{4,}")
# words that read like identifiers in prose but are not code symbols
STOP = {"grep", "src", "tools", "main", "line", "lines", "cite", "cited", "file",
        "files", "code", "docs", "commit", "task", "test", "tests", "rows", "row"}


def file_lines(path):
    with open(path, encoding="utf-8", errors="replace") as handle:
        return handle.read().split("\n")


def symbol_lines(path, symbol):
    """Line numbers in `path` that mention `symbol`, or None if grep finds none."""
    out = subprocess.run(["grep", "-n", symbol, path],
                         capture_output=True, text=True, cwd=".").stdout.strip()
    if not out:
        return None
    return [int(part.split(":", 1)[0]) for part in out.split("\n")]


def audit(doc):
    text = open(doc, encoding="utf-8").read()
    problems = []
    for match in CITE.finditer(text):
        rel, start, end = match.group(1), int(match.group(2)), int(match.group(3) or match.group(2))
        where = "{}:{} {}".format(doc, text[:match.start()].count("\n") + 1, match.group(0))
        if not os.path.exists(rel):
            problems.append("{}: no such file".format(where))
            continue
        lines = file_lines(rel)
        if start < 1 or end > len(lines) or start > end:
            problems.append("{}: outside {} ({} lines)".format(where, rel, len(lines)))
            continue
        # The symbol belongs to the citation itself: `sym` `rel:line`, or
        # `rel:line` `sym`. Anything else is prose and proves nothing.
        after = text[match.end():match.end() + 40]
        before = text[max(0, match.start() - 60):match.start()]
        symbol = None
        head = re.match(r"\s*`([A-Za-z_][A-Za-z0-9_]{3,})`", after)
        if head:
            symbol = head.group(1)
        else:
            tail = re.search(r"`([A-Za-z_][A-Za-z0-9_]{3,})`\s*$", before)
            if tail:
                symbol = tail.group(1)
        if not symbol:
            continue
        found = symbol_lines(rel, symbol)
        if found is None:
            problems.append("{}: {} appears nowhere in {}".format(where, symbol, rel))
        elif not any(start - 1 <= ln <= end + 1 for ln in found):
            problems.append("{}: {} is not in {}..{} (seen at {})".format(
                where, symbol, start, end, found[:4]))
    return problems


def main():
    total = bad = 0
    for doc in DOCS:
        problems = audit(doc)
        cites = len(CITE.findall(open(doc, encoding="utf-8").read()))
        total += cites
        bad += len(problems)
        print("{}: {} citations, {} problems".format(doc, cites, len(problems)))
        for problem in problems:
            print("  " + problem)
    print("total {} citations, {} problems".format(total, bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
