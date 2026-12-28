#!/usr/bin/env python3
"""Check the requested event and level regressions in offline WAV fixtures."""
import csv
import math
import os
from pathlib import Path
import struct
import sys
import wave


def wav_db(path):
    with wave.open(str(path), "rb") as wav:
        assert (wav.getnchannels(), wav.getsampwidth(), wav.getframerate(), wav.getnframes()) == (1, 2, 44100, 176400), path
        pcm = struct.unpack("<176400h", wav.readframes(176400))
    energy = sum(x * x for x in pcm)
    assert energy > 0, path
    return 10 * math.log10(energy / len(pcm) / 32768**2)


def read_rows(path):
    with path.open(newline="") as source:
        rows = {}
        for row in csv.DictReader(source):
            kind = row["kind"]
            assert kind not in rows, f"duplicate capture for {kind}"
            rows[kind] = row
        return rows


def main(path):
    rows = read_rows(path)
    # A portable capture uses the installed bundle in both runs. Compare with
    # a separately recorded reference and reject any run without that evidence.
    ref_dir = Path(os.environ.get("CRASH_REFERENCE_DIR") or path.parent)
    if ref_dir.resolve() == path.parent.resolve():
        raise SystemExit("Set CRASH_REFERENCE_DIR to a separate directory of reference captures")
    reference = read_rows(ref_dir / "comparison.csv")
    if not reference or any(r["reference_rules"] != "exact" for r in reference.values()):
        raise SystemExit("Set CRASH_REFERENCE_DIR to the directory of an independent exact capture")
    assert rows.keys() == reference.keys()

    legacy = {"racer-side": 14, "racer-end": 34, "traffic-side": 14,
              "traffic-end": 34, "solid-wall": 46, "solid-wall-side": 66}
    adjusted = {"cone", "metal-sign", "bin", "fence", "glass", "landing"}
    assert rows.keys() == set(legacy) | adjusted | {"wall-scrape", "car-scrape"}
    for kind, row in rows.items():
        ref = reference[kind]
        assert row["reference_rules"] == "built-in", kind
        assert row["reference_event"] == row["builtin_event"], kind
        assert row["same_event"] == "yes" and float(row["delta_db"]) == 0, kind
        actual = (path.parent / f"{kind}-builtin.wav").read_bytes()
        assert (path.parent / f"{kind}-after.wav").read_bytes() == actual, kind
        exact = wav_db(ref_dir / f"{kind}-after.wav")
        builtin = wav_db(path.parent / f"{kind}-builtin.wav")
        assert abs(exact - float(ref["reference_dbfs"])) < .001, kind
        assert abs(builtin - float(row["builtin_dbfs"])) < .001, kind
        assert abs(builtin - float(ref["builtin_dbfs"])) < .001, kind
        assert ref["same_event"] == ("yes" if ref["reference_event"] == ref["builtin_event"] else "no"), kind
        assert abs(builtin - float(row["reference_dbfs"])) < .001, kind
        assert abs(builtin - exact - float(ref["delta_db"])) < .001, kind
        assert row["builtin_event"] == ref["builtin_event"], kind
        assert (ref_dir / f"{kind}-builtin.wav").read_bytes() == actual, kind
        if kind in legacy:
            assert int(row["builtin_event"]) == legacy[kind], kind
            assert row["builtin_event"] == ref["reference_event"] and abs(builtin - exact) < .001, kind
            assert (ref_dir / f"{kind}-after.wav").read_bytes() == actual, kind
        if kind in adjusted:
            assert abs(builtin - exact) <= 2, (kind, builtin - exact)
    print("crash WAV comparison: legacy event/audio equality and object/landing levels within 2 dB: PASS")


if __name__ == "__main__":
    main(Path(sys.argv[1] if len(sys.argv) > 1 else "build/scratch/wav/comparison.csv"))
