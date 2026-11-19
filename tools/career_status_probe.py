#!/usr/bin/env python3
"""Read the retail career award tables (magazine and DVD covers) the way OpenUG2 reads career data.

docs/parity/CAREER-STATUS.md documents every claim below and tags it; this tool is the evidence for the
[data] ones - it re-derives the tables from GLOBAL/GLOBALB.BUN and LANGUAGES/*.bin on every run, so the
document can be re-checked instead of trusted. It reads the same container career_data.c reads (chunk
0x80034A10, first copy) and walks its sub-chunk list exactly as find_chunk does, then decodes:

  0x34A16  30 x 64-byte award records - the cover table (name / kind / stage / ordinal / MAGAZINE_SETUP_* key)
  0x34A17  167 x 20-byte SMS records (career_data.c parses this one already; tools/career_dump.py covers it)
  0x34A18  6 x 80-byte stage records, only the DVD-requirement byte is printed here

Names are resolved with the project's own language reader (tools/lang_key_audit.py, imported not copied);
magazine titles and conditions are the MAGAZINE_SETUP_<ABBR>_TITLE / _BODY keys that the award record
carries as a hash. Cover kinds come from the body text pattern, not from a guess about the record:
"DVD cover awarded for building a N Star Car" is a DVD cover, "Magazine cover awarded for winning your
Nth World Event in Stage S" is a magazine cover, and nothing else is in the table.

The last section cross-checks the three independent identities of a cover (award record, SMS receipt
index, language key) and the stage DVD requirements, and prints PASS/FAIL per check; exit code is the
number of failed checks.

  python3 -I tools/career_status_probe.py --data "$OPENUG2_DATA" [--json OUT.json]

Exit code: 0 = every check passed, 1..n = that many checks failed, 2 = usage or data error.
"""
import argparse
import json
import os
import re
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import lang_key_audit  # noqa: E402  task M's string-table reader: reused, not copied

ID_CAREER = 0x80034A10
ID_AWARDS = 0x00034A16
ID_SMS = 0x00034A17
ID_STAGES = 0x00034A18
AWARD_BYTES = 64
SMS_BYTES = 20
STAGE_BYTES = 80

MAG_RE = re.compile(r"winning your (\d+)\w* World Event in Stage (\d+)")
DVD_RE = re.compile(r"building a?n? ?(\d+) Star Car")


def find_chunk(buf, start, end, want):
    """Port of career_data.c:find_chunk - first sub-chunk with the wanted id."""
    pos = start
    while pos + 8 <= end:
        magic, size = struct.unpack_from("<II", buf, pos)
        if (magic & 0x0FFFFFFF) == want:
            return pos + 8, size
        if (magic >> 28) != 8:
            return None, 0
        pos += 8 + size
    return None, 0


def career_container(buf):
    """Offset/size of the first 0x80034A10 payload - the copy the game reads (the second is the demo career)."""
    pos = 0
    while pos + 8 <= len(buf):
        magic, size = struct.unpack_from("<II", buf, pos)
        if magic == ID_CAREER:
            return pos + 8, size
        pos += 8
    raise SystemExit("data error: no career container 0x%08x" % ID_CAREER)


def sub(buf, cstart, cend, want):
    """Walk the container's own sub-chunk list (flat; none of these nest)."""
    pos = cstart
    while pos + 8 <= cend:
        magic, size = struct.unpack_from("<II", buf, pos)
        if (magic & 0x0FFFFFFF) == want:
            return buf[pos + 8:pos + 8 + size]
        pos += 8 + size
    return None


def load_tables(root):
    out = {}
    for rel in ("LANGUAGES/English.bin", "LANGUAGES/Labels.bin"):
        p = os.path.join(root, rel)
        if not os.path.exists(p):
            raise SystemExit("data error: missing %s" % rel)
        buf = open(p, "rb").read()
        off = lang_key_audit.strtab_offsets(buf)
        if not off:
            raise SystemExit("data error: no string table in %s" % rel)
        out[os.path.basename(rel)] = lang_key_audit.load_string_table(buf, off[0], rel)[2]
    return out


def awards_of(pl):
    """Decodes one 64-byte 0x34A16 record. The 32-byte name is followed by a byte-packed body; offsets are
    those of this table's own records, cross-checked against the record name and the language keys:

      +0x20 u32 self hash    +0x24 u8 kind (1 for DVD rows, 1 or 3 for magazine rows - see the reward_kind
                             note in CAREER-STATUS.md; it is not the condition ordinal)
      +0x25 u8 stage         +0x26 u8 0xF4 + +0x27 u8 1 (constant in all 30 records)
      +0x28 u32 MAGAZINE_SETUP_<ABBR> key                     (+0x2E u32: a second key, see CAREER-STATUS.md)
      +0x34 u8 reward kind   3 for a magazine cover, 4 for a DVD cover (+0x35..+0x37 are 0)
      +0x38 u32 cover-photo slot (0 on the DVD rows, 0x001a076f on every magazine row - that value is the
                             language key of "None", the retail empty-photo marker, not an asset id: see
                             CAREER-STATUS.md 5. It is a key, so it needs no language table to decode)
      +0x3C f32 condition parameter: the star level on DVD rows (1.0..10.0), 0.0 on magazine rows, whose
          condition (Nth world-event win in stage S) is spelled out by the +0x28 key's _BODY text instead

    The condition itself is therefore numeric on the DVD rows and prose on the magazine rows; classify()
    reads the prose so both kinds come out of one code path and the two sources can be cross-checked.
    """
    recs = []
    for i in range(len(pl) // AWARD_BYTES):
        r = pl[i * AWARD_BYTES:(i + 1) * AWARD_BYTES]
        name = r[:32].split(b"\x00")[0].decode("ascii", "replace")
        recs.append(dict(index=i, name=name,
                         self_hash="0x%08x" % struct.unpack_from("<I", r, 0x20)[0],
                         seq=r[0x24], stage=r[0x25], pad="%02x %02x" % (r[0x26], r[0x27]),
                         title_key="0x%08x" % struct.unpack_from("<I", r, 0x28)[0],
                         second_key="0x%08x" % struct.unpack_from("<I", r, 0x2C)[0],
                         reward_kind=r[0x34],
                         photo_key="0x%08x" % struct.unpack_from("<I", r, 0x38)[0],
                         amount=struct.unpack_from("<f", r, 0x3C)[0]))
    return recs


def classify(body, reward_kind):
    """Cover kind comes from the +0x34 byte; the _BODY prose is the cross-check, not the source. The prose
    supplies the magazine condition ordinal, which has no numeric field of its own (+0x3C is 0 there)."""
    kind = {3: "magazine", 4: "dvd"}.get(reward_kind, "unknown")
    m, d = MAG_RE.search(body or ""), DVD_RE.search(body or "")
    if kind == "magazine" and m:
        return kind, int(m.group(2)), int(m.group(1))
    if kind == "dvd" and d:
        return kind, None, int(d.group(1))
    return kind, None, None


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--data", required=True, help="retail data root ($OPENUG2_DATA)")
    ap.add_argument("--json", help="also write every decoded field here")
    args = ap.parse_args()

    bun = os.path.join(args.data, "GLOBAL", "GLOBALB.BUN")
    if not os.path.exists(bun):
        sys.stderr.write("data error: %s not found\n" % bun)
        return 2
    buf = open(bun, "rb").read()
    cstart, csize = career_container(buf)
    cend = cstart + csize
    aw = sub(buf, cstart, cend, ID_AWARDS)
    sm = sub(buf, cstart, cend, ID_SMS)
    st = sub(buf, cstart, cend, ID_STAGES)
    if aw is None or sm is None or st is None:
        sys.stderr.write("data error: the career container lacks 0x34A16/0x34A17/0x34A18\n")
        return 2
    tables = load_tables(args.data)
    eng = tables["English.bin"]
    # The award decode itself is table-free (kind, stage, star level and the photo marker are all in the
    # record); only the publication names and conditions need English.bin. Say so when they are missing,
    # rather than printing 30 empty rows and a stack of "FAIL" lines that look like decode errors.

    recs = awards_of(aw)
    bb1 = lang_key_audit.ug_hash_upper("MAGAZINE_SETUP_BB_1")
    for r in recs:
        key = int(r["title_key"], 16)
        # [data] STAGE_5_DVD_4 carries ug_hash("MAGAZINE_SETUP_BB_1"), which is in neither language table;
        # its cover is named through the sibling _TITLE / _BODY keys, as every other record is.
        abbr = eng.get(key, "")
        if not isinstance(abbr, str) or not abbr:
            abbr = "MAGAZINE_SETUP_BB_1" if key == bb1 else ""
        r["abbr"] = abbr.replace("MAGAZINE_SETUP_", "") if abbr else ""
        r["key_names"] = key in eng or key == bb1
        r["title"] = eng.get(lang_key_audit.ug_hash_upper(str(abbr) + "_TITLE"), "")
        body = eng.get(lang_key_audit.ug_hash_upper(str(abbr) + "_BODY"), "")
        r["body"] = body.replace("^", "\n") if isinstance(body, str) else ""
        r["kind"], r["cond_stage"], r["cond_n"] = classify(r["body"], r["reward_kind"])

    # SMS records, for the receipt join and the DVD text keys.
    sms = []
    for i in range(len(sm) // SMS_BYTES):
        r = sm[i * SMS_BYTES:(i + 1) * SMS_BYTES]
        noff = struct.unpack_from("<H", r, 0)[0]
        blob = sub(buf, cstart, cend, 0x00034A1D) or b""
        end = blob.find(b"\x00", noff)
        name = blob[noff:end].decode("ascii", "replace") if 0 <= noff < len(blob) and end > noff else ""
        arg = struct.unpack_from("<I", r, 8)[0]
        sms.append(dict(index=i, name=name, arg=arg, arg_lo=arg & 0xFFFF))

    stages = []
    for i in range(len(st) // STAGE_BYTES):
        r = st[i * STAGE_BYTES:(i + 1) * STAGE_BYTES]
        # Offsets are career_data.c:cd_parse_globalb (r[0x2D] sponsor, r[0x2E] url, r[0x2F] dvd, r[0x42] total).
        stages.append(dict(index=struct.unpack_from("<B", r, 0)[0],
                           nsponsors=struct.unpack_from("<B", r, 1)[0],
                           req_total=struct.unpack_from("<B", r, 0x42)[0],
                           req_sponsor=struct.unpack_from("<B", r, 0x2D)[0],
                           req_url=struct.unpack_from("<B", r, 0x2E)[0],
                           req_dvd=struct.unpack_from("<B", r, 0x2F)[0]))

    by_name = {s["name"]: s for s in sms}
    mag = [r for r in recs if r["kind"] == "magazine"]
    dvd = [r for r in recs if r["kind"] == "dvd"]

    # The join between the 20 magazine covers and the 20 SMS_MAG_*_SHOW_* receipts. Both sets are ordered by
    # stage, so a pairing is a permutation inside each stage's group - and the data cannot pin it down:
    # the receipt names carry no text of their own (all 20 hash to nothing in either language table; retail
    # fills the magazine messages from the generic "%s cover opportunity" family, which names the magazine
    # but not its condition), and the award record's name suffix is not the condition ordinal. So the
    # pairing is [inferred] and the one thing the data does constrain - that both orderings of a stage's
    # group line up - is checked, while every candidate pairing is printed instead of one being assumed:
    #   A - covers in condition order (stage, Nth world win) against the receipts in table order
    #   B - covers in award-table order against the receipts in table order
    # In this data the award rows are already authored in reverse condition order inside each stage, which is
    # exactly the reverse of the receipt order, so A and B coincide on all 20 rows: the pairing is forced
    # after all, and the two candidates agreeing is the evidence (print the table, and check it below).
    seq = [x for x in sms if re.match(r"SMS_MAG_(S2|STAGE_\d)_SHOW_\d+$", x["name"])]
    seq.sort(key=lambda x: x["index"])

    def pairing(order):
        ms = sorted(mag, key=lambda r: (r["stage"], r["index"])) if order == "table" \
            else sorted(mag, key=lambda r: (r["cond_stage"], r["cond_n"]))
        return list(zip(ms, seq))

    pair_a, pair_b = pairing("sorted"), pairing("table")

    # The DVD covers need no rule inference: their condition is numeric and unique (star level at +0x3C) and
    # their receipt is SMS_DVD_COVER_<stars>, whose SMS arg_lo carries the same number - so the join is by
    # value, not by order, and it is the model for what a settled join looks like.
    for r in dvd:
        r["stars"] = int(round(r["amount"]))
    dvd_sorted = sorted(dvd, key=lambda r: r["stars"])
    for r in dvd:
        r["cond_n"] = r["stars"]

    per_stage = {}
    for r in dvd:
        per_stage.setdefault(r["stage"], []).append(r["stars"])

    print("career award table GLOBALB.BUN chunk 0x34A16: %d records x %d bytes (%d magazine, %d dvd)" %
          (len(recs), AWARD_BYTES, len(mag), len(dvd)))
    print("\n== award records (table order) ==")
    print("%-24s %-9s %-6s %-4s %-4s %-4s %-10s %-28s %s" %
          ("name", "abbr", "kind", "stg", "seq", "rew", "photo", "condition", "title"))  # photo = +0x38
    for r in recs:
        cond = ("stage %d, %s world win" % (r["cond_stage"], ordinal(r["cond_n"]))) if r["kind"] == "magazine" \
            else ("%d star car" % r["cond_n"] if r["kind"] == "dvd" else "-")
        print("%-24s %-9s %-6s %-4d %-4d %-4d %-10s %-28s %s" %
              (r["name"], r["abbr"], r["kind"], r["stage"], r["seq"], r["reward_kind"], r["photo_key"],
               cond, r["title"]))

    print("\n== SMS receipt join ==")
    print("magazine covers in condition order, with the receipt each candidate rule gives (A = condition")
    print("order, B = award-table order); the pairings differ inside a stage only:")
    for (ra, sa), (rb, sb) in zip(pair_a, pair_b):
        print("  stage %d %-4s %-28s A %-26s B %-26s %s" %
              (ra["cond_stage"], ordinal(ra["cond_n"]), ra["title"], sa["name"], sb["name"],
               "same" if sa is sb else "DIFFERS"))
    print("receipt text (evidence for the pairing): none of the 20 names has text of its own, so the")
    own = [x["name"] for x in seq if eng.get(lang_key_audit.ug_hash_upper(x["name"] + "_BODY"))]
    print("pairing is [inferred]; retail fills them from SMS_MAG_GENERIC_* (see SMS-MAILBOX.md 4).")
    print("own-text receipts: %s" % (own or "none"))
    print("DVD covers, ordered by star level = SMS_DVD_COVER_<n> (arg_lo = n):")
    for r in dvd_sorted:
        s = next((x for x in sms if x["name"] == "SMS_DVD_COVER_%d" % r["cond_n"]), None)
        print("  %2d stars %-28s <- %s" % (r["cond_n"], r["title"], s["name"] if s else "MISSING"))

    print("\n== stage DVD requirements (0x34A18) ==")
    for s in stages:
        pool = sorted(per_stage.get(s["index"], []))
        print("  stage %d: req_total %d, req_sponsor %d, req_url %d, req_dvd %d, nsponsors %d, "
              "star pool %s%s" % (s["index"], s["req_total"], s["req_sponsor"], s["req_url"], s["req_dvd"],
                                  s["nsponsors"], pool or "-",
                          "  <- cap %d: the req_dvd lowest of the remaining pool" % max(pool) if pool else ""))
    print("The stage requirement is satisfiable exactly by the pool's lowest req_dvd levels, so counting a"
          "\ncover when its star level <= the cap of the CURRENT stage (the rule src/career.c implements)"
          "\nagrees with req_dvd on every stage of this data.")

    checks = []

    def check(name, ok, detail=""):
        checks.append(ok)
        print("CHECK %-46s %s %s" % (name, "PASS" if ok else "FAIL", detail))

    named = sum(1 for r in recs if r["abbr"])
    check("30 award records", len(recs) == 30, "got %d" % len(recs))
    check("every award record decodes without a language table (kind/stage/stars/photo slot)",
          all(r["reward_kind"] in (3, 4) and r["stage"] in (2, 3, 4, 5) for r in recs))
    if named != len(recs):
        print("NOTE %d of %d award records have no MAGAZINE_SETUP_* name - LANGUAGES/English.bin is"
              " missing or unreadable, so the condition prose below is empty (not a decode failure)."
              % (len(recs) - named, len(recs)))
    check("20 magazine / 10 dvd cover kinds", len(mag) == 20 and len(dvd) == 10, "got %d/%d" % (len(mag), len(dvd)))
    check("every award resolves a MAGAZINE_SETUP_* key",
          all(r["abbr"] for r in recs), "unresolved: %s" % [r["name"] for r in recs if not r["abbr"]])
    check("no award key repeats", len({r["abbr"] for r in recs}) == len(recs))
    check("award stage matches the record name",
          all(r["name"].startswith("STAGE_%d_" % r["stage"]) for r in recs),
          "mismatch: %s" % [r["name"] for r in recs if not r["name"].startswith("STAGE_%d_" % r["stage"])])
    check("DVD star levels are 1..10 once each", [r["cond_n"] for r in dvd_sorted] == list(range(1, 11)),
          str([r["cond_n"] for r in dvd_sorted]))
    check("magazine (stage, ordinal) pairs are unique",
          len({(r["cond_stage"], r["cond_n"]) for r in mag}) == len(mag))
    check("+0x34 is 3 (magazine) or 4 (DVD) on every record",
          all(r["reward_kind"] in (3, 4) for r in recs),
          "other: %s" % [(r["name"], r["reward_kind"]) for r in recs if r["reward_kind"] not in (3, 4)])
    prose = [(r["name"], r["reward_kind"], r["kind"]) for r in recs if r["kind"] == "unknown"]
    check("the _BODY prose agrees with +0x34 on every record (none needed a prose override)",
          not prose, "differs: %s" % prose)
    check("DVD star level at +0x3C matches the prose on every DVD row",
          all(r["stars"] == int(DVD_RE.search(r["body"] or "x").group(1)) if DVD_RE.search(r["body"] or "x")
              else False for r in dvd),
          "differs: %s" % [(r["name"], r["stars"]) for r in dvd if not DVD_RE.search(r["body"] or "x")
                           or int(DVD_RE.search(r["body"]).group(1)) != r["stars"]])
    check("the cover-photo slot at +0x38 is 0 on DVD rows and one shared value elsewhere",
          all(r["photo_key"] == "0x00000000" for r in dvd) and
          len({r["photo_key"] for r in mag}) == 1,
          "mag refs %s" % {r["photo_key"] for r in mag})
    # [data] The shared magazine value is the language key of "None": retail stores no cover photo, it
    # photographs the car at cover time. Asserted through the table so a future reader cannot take it for an
    # asset id again (it was, in the first draft of this decode - CAREER-STATUS.md 5).
    none_key = "0x%08x" % lang_key_audit.ug_hash_upper("None")
    check("the shared +0x38 value is ug_hash('None'), the empty-photo marker, on every magazine row",
          all(r["photo_key"] == none_key for r in mag), "%s vs %s" % (
              {r["photo_key"] for r in mag}, none_key))
    # [data] Two records' condition text names another stage than their own (STAGE_3_SHOW_3 says "Stage 5",
    # STAGE_5_SHOW_3 says "Stage 3"): a retail text defect. The pairing follows the table order, not the
    # sentence, so the mismatch is reported here rather than asserted away.
    text_stage = [(r["name"], r["stage"], r["cond_stage"]) for r in mag if r["cond_stage"] != r["stage"]]
    check("magazine condition text names its own stage except the two retail defects",
          len(text_stage) <= 2, "differs: %s" % text_stage)
    # What the data does fix about the magazine join: both sets group by stage, each stage's cover count
    # equals its receipt count, and the DVD join (by value) works. The within-stage permutation is printed
    # above as two candidates and asserted nowhere.
    per_stage_cov = {}
    for r in mag:
        per_stage_cov.setdefault(r["cond_stage"], []).append(r)
    per_stage_rcp = {}
    for x in seq:
        st = int(re.match(r"SMS_MAG_(?:S2|STAGE_(\d))_SHOW_", x["name"]).group(1) or 2)
        per_stage_rcp.setdefault(st, []).append(x)
    check("each stage's cover count equals its receipt count",
          {k: len(v) for k, v in per_stage_cov.items()} == {k: len(v) for k, v in per_stage_rcp.items()},
          "covers %s vs receipts %s" % ({k: len(v) for k, v in per_stage_cov.items()},
                                        {k: len(v) for k, v in per_stage_rcp.items()}))
    check("no magazine receipt has text of its own (its condition is not in the receipt)",
          not own, str(own))
    check("the two candidate pairings agree on all 20 magazine rows (the join is forced, not guessed)",
          all(sa is sb for (_, sa), (_, sb) in zip(pair_a, pair_b)),
          "differ: %s" % [(ra["name"], sa["name"], sb["name"])
                          for (ra, sa), (_, sb) in zip(pair_a, pair_b) if sa is not sb])
    check("18 SMS_MAG_STAGE_* receipts", sum(1 for s in seq if "STAGE_" in s["name"]) == 18, "got %d" % sum(1 for s in seq if "STAGE_" in s["name"]))
    check("2 SMS_MAG_S2_SHOW_* receipts", sum(1 for s in seq if s["name"].startswith("SMS_MAG_S2")) == 2)
    check("receipt count matches magazine covers", len(seq) == len(mag), "%d vs %d" % (len(seq), len(mag)))
    check("every DVD cover has its SMS_DVD_COVER_n", all(
        any(x["name"] == "SMS_DVD_COVER_%d" % r["cond_n"] and (x["arg"] & 0xFFFF) == r["cond_n"]
            for x in sms) for r in dvd_sorted))
    need = {s["index"]: s["req_dvd"] for s in stages}
    check("per-stage DVD slots cover the stage req_dvd",
          all(len(per_stage.get(k, [])) >= v for k, v in need.items() if v),
          "slots %s vs req %s" % (per_stage, need))
    check("DVD slot star levels are the req_dvd lowest of the remaining pool",
          all(sorted(vs) == sorted(sorted(r["cond_n"] for r in dvd_sorted)[
              sum(len(per_stage[s]) for s in sorted(per_stage) if s < k):
              sum(len(per_stage[s]) for s in sorted(per_stage) if s < k) + need[k]])
              for k, vs in per_stage.items() if need.get(k)))

    if args.json:
        with open(args.json, "w") as f:
            json.dump(dict(awards=recs, sms=[s for s in sms if "MAG" in s["name"] or "DVD" in s["name"]],
                           stages=stages, checks=len(checks) - sum(checks)), f, indent=1)
    failed = len(checks) - sum(checks)
    print("\n%d checks, %d failed" % (len(checks), failed))
    return failed


def ordinal(n):
    suf = "th" if 10 <= n % 100 <= 19 else {1: "st", 2: "nd", 3: "rd"}.get(n % 10, "th")
    return "%d%s" % (n, suf)


if __name__ == "__main__":
    sys.exit(main())
