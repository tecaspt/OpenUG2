#!/usr/bin/env python3
"""Compare a pre-change mono callback capture with its stereo counterpart."""
import argparse
import array
import json
import math
from pathlib import Path


def pcm(path):
    samples = array.array("h")
    samples.frombytes(Path(path).read_bytes())
    return samples


def delta_db(before, after):
    a = sum(x*x for x in before)
    b = sum(x*x for x in after)
    if not a or not b:
        return 0.0 if a == b else float("inf")
    return 10 * math.log10(b/a)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mono")
    parser.add_argument("stereo")
    parser.add_argument("--json", dest="output")
    parser.add_argument("--channels", type=int, choices=(1, 2), default=2)
    args = parser.parse_args()
    mono, stereo = pcm(args.mono), pcm(args.stereo)
    if not mono or len(stereo) != args.channels * len(mono):
        parser.error("captures must contain the same nonzero frame count (mono and stereo)")
    folded = ([(stereo[2*i] + stereo[2*i+1]) * .5 for i in range(len(mono))]
              if args.channels == 2 else stereo)
    result = {
        "frames": len(mono),
        "fold": "(L+R)/2" if args.channels == 2 else "native mono",
        "rms_delta_db": delta_db(mono, folded),
        "worst_1024_frame_delta_db": max(abs(delta_db(mono[i:i+1024], folded[i:i+1024]))
                                         for i in range(0, len(mono), 1024)),
        "max_sample_error_s16": max(abs(a-b) for a, b in zip(mono, folded)),
        "mono_peak_s16": max(map(abs, mono)),
        "stereo_peak_s16": max(map(abs, stereo)),
    }
    result["within_0_1_db"] = abs(result["rms_delta_db"]) <= .1 and result["worst_1024_frame_delta_db"] <= .1
    output = json.dumps(result, indent=2) + "\n"
    print(output, end="")
    if args.output:
        Path(args.output).write_text(output)
    return 0 if result["within_0_1_db"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
