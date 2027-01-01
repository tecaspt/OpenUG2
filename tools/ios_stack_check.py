#!/usr/bin/env python3
"""Check selected iOS host stack frames using compiler-generated .su files.

The observed iPad main-thread usable stack was 1,032,192 bytes. Limiting main
itself to 512 KiB leaves room for callers, loader frames, libraries and runtime
use. The 64 KiB world_load_ex limit guards against large loader locals.
The renderer uses variable-length arrays later in main. GCC reports its
fixed part as dynamic, so this check covers only the startup reservation.
Nested calls and variable-length arrays can use more stack.
Host compiler results do not replace measurements on the actual iOS build.
"""

import pathlib
import re
import subprocess
import sys
import tempfile


LIMITS = {"main": 512 * 1024, "world_load_ex": 64 * 1024}


def check_report(path, function, limit):
    if not path.is_file():
        raise ValueError(f"missing stack-usage report: {path.name}")
    # GCC may emit clones such as .constprop.0; SDL can rename main.
    names = ("main", "SDL_main") if function == "main" else (function,)
    pattern = re.compile(r"^(?:" + "|".join(names) + r")(?:[.$].*)?$")
    matches = []
    for line in path.read_text().splitlines():
        fields = line.split("\t")
        if len(fields) < 3:
            continue
        name = fields[0].rsplit(":", 1)[-1]
        if pattern.fullmatch(name):
            try:
                size = int(fields[1])
            except ValueError as exc:
                raise ValueError(f"invalid stack size for {name}: {fields[1]}") from exc
            kind = fields[2].strip()
            qualifiers = {q.strip() for q in kind.split(",")}
            if size < 0 or qualifiers not in ({"static"}, {"dynamic", "bounded"}, {"dynamic"}):
                raise ValueError(f"invalid stack measurement for {name}")
            if qualifiers == {"dynamic"}:
                if function != "main":
                    raise ValueError(f"unbounded dynamic stack usage for {name}")
                kind = "fixed portion only, excludes variable-length arrays"
            matches.append((name, size, kind))
    if not matches:
        raise ValueError(f"missing {function} measurement in {path.name} (possibly inlined)")
    for name, size, kind in matches:
        print(f"{name}: {size} bytes ({kind}), limit {limit} bytes")
        if size > limit:
            raise ValueError(f"{name} exceeds stack-frame budget")


def main():
    if len(sys.argv) < 2:
        raise ValueError("pass the compiler and iOS host compile flags as arguments")
    scratch = pathlib.Path("build/scratch")
    scratch.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="ios-stack-", dir=scratch) as tmp:
        for source, function in (("main", "main"), ("world", "world_load_ex")):
            output = pathlib.Path(tmp) / f"{source}.o"
            command = sys.argv[1:] + ["-O2", "-fstack-usage", "-c", f"src/{source}.c", "-o", str(output)]
            subprocess.run(command, check=True)
            check_report(output.with_suffix(".su"), function, LIMITS[function])
    print("iOS host stack-frame check: PASS (per-frame host estimates only)")


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, subprocess.CalledProcessError) as exc:
        print(f"iOS host stack-frame check: FAIL: {exc}", file=sys.stderr)
        sys.exit(1)
