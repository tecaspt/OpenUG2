#!/usr/bin/env python3
"""Generate fe_binding.h identity tables from the game's own FNG parser.

The five fields fe_identity_find matches on live in UgFngObject { guid, name_hash, parent_guid,
type, res_index }, and which retail tag ends up in each slot is decided by ug_fng_parse, not by us.
So the only trustworthy source for a table is that parser: this tool compiles and runs
tools/fng_identity_dump.c, which prints exactly those fields per object in parse order. Re-reading
the tags in Python is not enough -- the first version of this script did that through fng_dump.py
and produced rows whose guid/parent columns were the hierarchy's storage id and array index, which
the committed hand-made tables (e.g. fe_UI_CareerCarLot) do not use.

--verify is the gate: it re-derives every table listed in CROSS_CHECK and requires byte-equality
with what is already committed. Trust generated output for a new package only after that passes.

  python3 -I tools/fe_binding_gen.py --data "$OPENUG2_DATA" --verify
  python3 -I tools/fe_binding_gen.py --data "$OPENUG2_DATA" --all-status
  python3 -I tools/fe_binding_gen.py --data "$OPENUG2_DATA" UI_MagazineView.fng
"""
import argparse
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)

# The family task AS hosts. Names and bundles are the retail ones (docs/parity/CAREER-STATUS.md 5):
# the Status family sits in GLOBAL/GlobalB.lzc, the magazine screens and the reputation "Visual
# Rating" asset popup in FRONTEND/FrontB.lzc. Order is the order they get appended to
# fe_binding_sets.
STATUS_PACKAGES = [
    "UI_Status_Master.fng",
    "UI_Status_Career.fng",
    "UI_Status_Region.fng",
    "UI_Status_DVD.fng",
    "UI_Menu_Asset_Reputation.fng",
    "UI_MagazineSelect.fng",
    "UI_MagazineView.fng",
    "UI_MagazineBack.fng",
    "UI_MagazineReward.fng",
]

# Already-committed tables this generator must reproduce exactly before its output is trusted.
CROSS_CHECK = [
    ("UI_CareerCarLot.fng", "fe_UI_CareerCarLot"),
    ("UI_CareerWorldMap.fng", "fe_UI_CareerWorldMap"),
    ("UI_Paint.fng", "fe_UI_Paint"),
    ("UI_postrace.fng", "fe_UI_postrace"),
]

DUMPER = "fng_identity_dump"
DUMPER_SRC = ["tools/fng_identity_dump.c",
              "src/ugui/ugui_bundle.c", "src/ugui/ugui_codec.c", "src/ugui/ugui_fng.c",
              "src/ugui/ugui_util.c", "src/ugui/ugui_anim.c"]

ROW_RE = re.compile(r"\{0x([0-9a-f]{8})u,0x([0-9a-f]{8})u,0x([0-9a-f]{8})u,(-?\d+),(-?\d+)\}")


def build_dumper():
    """Compile the identity dumper into build/ (the tree's conventional output dir)."""
    out = os.path.join(ROOT, "build", DUMPER)
    os.makedirs(os.path.dirname(out), exist_ok=True)
    cmd = ["cc", "-std=c99", "-D_DEFAULT_SOURCE", "-Wall", "-Wextra", "-I", "src"] \
        + [os.path.join(ROOT, s) for s in DUMPER_SRC] + ["-lm", "-o", out]
    subprocess.run(cmd, cwd=ROOT, check=True)
    return out


def package_index(data_root):
    """package name -> bundle-relative path, from fng_dump.py --list."""
    listing = subprocess.run(
        [sys.executable, "-I", os.path.join(HERE, "fng_dump.py"), "--data", data_root, "--list"],
        cwd=ROOT, capture_output=True, text=True, check=True).stdout
    idx = {}
    for line in listing.splitlines():
        parts = line.split()
        if len(parts) >= 2:
            idx[parts[0]] = parts[1]
    return idx


def dump(dumper, data_root, idx, package):
    """Rows for a package as (guid, name_hash, parent, type, res_index) tuples, in parse order."""
    bundle = idx.get(package)
    if not bundle:
        raise SystemExit("package not found in the retail bundles: %s" % package)
    r = subprocess.run([dumper, data_root, bundle, package], cwd=ROOT,
                       capture_output=True, text=True)
    if r.returncode != 0:
        raise SystemExit("dump failed for %s: %s" % (package, r.stderr.strip()))
    rows = []
    for line in r.stdout.splitlines():
        f = line.split(",")
        rows.append((int(f[1], 16), int(f[2], 16), int(f[3], 16), int(f[4]), int(f[5])))
    return rows


def ident_for(package):
    return "fe_" + re.sub(r"[^0-9A-Za-z_]+", "_", package[:-4 if package.endswith(".fng") else None])


def emit(ident, package, rows_):
    print("static const FeIdentity %s[] = {" % ident)
    for guid, h, parent, ty, res in rows_:
        print(" {0x%08xu,0x%08xu,0x%08xu,%d,%d}," % (guid, h, parent, ty, res))
    print("};")
    print('/* append to fe_binding_sets: */\n {"%s", %s, sizeof %s/sizeof %s[0]},'
          % (package, ident, ident, ident))


def parse_committed(header, name):
    """Rows of one committed `static const FeIdentity <name>[] = {...};` table."""
    m = re.search(r"static const FeIdentity %s\[\] = \{(.*?)\n\};" % re.escape(name), header, re.S)
    if not m:
        return None
    return [(int(x, 16), int(y, 16), int(z, 16), int(t), int(r))
            for x, y, z, t, r in ROW_RE.findall(m.group(1))]


def verify(dumper, data_root, idx):
    header = open(os.path.join(ROOT, "src", "fe_binding.h")).read()
    bad = 0
    sample = "{0x02ddf58cu,0x000e1d31u,0x00000000u,5,0},"
    m = ROW_RE.search(sample)
    ok = m and m.groups() == ("02ddf58c", "000e1d31", "00000000", "5", "0")
    bad += not ok
    print("CHECK row grammar round-trips%s" % ("" if ok else " FAIL"))
    for package, sym in CROSS_CHECK:
        gen = dump(dumper, data_root, idx, package)
        old = parse_committed(header, sym)
        if old is None:
            print("FAIL %s: %s absent from src/fe_binding.h" % (package, sym))
            bad += 1
            continue
        if gen == old:
            print("CHECK %s %d rows match the committed %s" % (package, len(gen), sym))
        else:
            bad += 1
            print("FAIL %s: generated %d rows, committed %d" % (package, len(gen), len(old)))
            for i, (a, b) in enumerate(zip(gen, old)):
                if a != b:
                    print("   first diff row %d: generated %s vs committed %s" % (i, a, b))
                    break
    print("verify: %d failures" % bad)
    return bad


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--data", required=True)
    ap.add_argument("--all-status", action="store_true")
    ap.add_argument("--verify", action="store_true")
    ap.add_argument("packages", nargs="*")
    a = ap.parse_args()
    if not os.path.isabs(a.data):
        print("error: --data must be an absolute retail root", file=sys.stderr)
        return 2
    dumper = build_dumper()
    idx = package_index(a.data)
    if a.verify:
        return 1 if verify(dumper, a.data, idx) else 0
    pkgs = (STATUS_PACKAGES if a.all_status else []) + list(a.packages)
    if not pkgs:
        print("error: no packages named (or use --all-status/--verify)", file=sys.stderr)
        return 2
    for pkg in pkgs:
        emit(ident_for(pkg), pkg, dump(dumper, a.data, idx, pkg))
    return 0


if __name__ == "__main__":
    sys.exit(main())
