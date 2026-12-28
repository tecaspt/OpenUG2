#!/usr/bin/env python3
"""Count event types in installed intro and ending tracks."""
import collections
import pathlib
import sys

root = pathlib.Path(sys.argv[1]) / "NIS"
counts = collections.defaultdict(lambda: [0, 0])
for column, prefix in enumerate(("Intro", "Ending")):
    for path in sorted(root.glob(f"Scene_{prefix}Nis*_EvtTrk.txt")):
        for line in path.read_text(errors="replace").splitlines():
            parts = line.split()
            if len(parts) >= 3 and parts[0] == "EVENT:":
                counts[parts[2]][column] += 1
print("| Kind | Intro | Ending |")
print("| --- | ---: | ---: |")
for kind, (intro, ending) in sorted(counts.items()):
    print(f"| {kind} | {intro} | {ending} |")
