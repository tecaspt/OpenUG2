# Retail NFSU2 PC profile save — format notes

Research notes for reading a retail *Need for Speed: Underground 2* PC profile save
(`Player.sav`, 54 966 bytes, `SPEED2.EXE`). Companion code: `src/retail_save.{c,h}` and
`tools/retail_save_dump.c` (`make retail-save-dump`).

Nothing here is copied from another project's source. Every fact is either measured on the sample
save (`[measured]`), reproduced by recomputation (`[recomputed]`), stated by a public source
(`[upstream]`), or a reasoned guess (`[inferred]`) — and the guesses are labelled so nobody builds on
them by accident. The sample itself is not in this repository and no bytes or hashes of it are
recorded here.

## Confidence tags used below

| Tag | Meaning |
| --- | --- |
| `[recomputed]` | Proven: recomputing it from the bytes reproduces the stored value exactly. |
| `[measured]` | Observed on the sample: consistent and structural, but not self-checking. |
| `[upstream]` | Claimed by a public source; used as a pointer to look, never as proof. |
| `[inferred]` | Best guess from one save. Do not depend on it. |

## 1. The container

All integers are 32-bit **little-endian** unless stated. The file is a `20CM` container: a 28-byte
header, then "block A", then "block B".

| Offset | Size | Field | Sample | Tag |
| --- | --- | --- | --- | --- |
| `0x00` | 4 | magic, the four bytes `20CM` | `20CM` | `[measured]` |
| `0x04` | 4 | total file length | 54966 | `[recomputed]` — equals the file size |
| `0x08` | 4 | block A length | 8 | `[recomputed]` — see §2 |
| `0x0C` | 4 | block B length | 54930 | `[recomputed]` — see §2 |
| `0x10` | 4 | checksum of block A | 0xF287C0BB | `[recomputed]` |
| `0x14` | 4 | checksum of block B | 0xBE9FE0FE | `[recomputed]` |
| `0x18` | 4 | checksum of `0x00..0x17` | 0xAFBAF95A | `[recomputed]` |
| `0x1C` | 4 | block A: compatibility tag | 0x10D | `[measured]` |
| `0x20` | 4 | block A: body size, repeats `0x0C` | 54930 | `[measured]` |
| `0x24` | 54930 | block B — the profile payload | — | `[recomputed]` |

28 + 8 + 54930 = 54966 with no padding, so the three sizes are a complete partition of the file
`[measured]`.

This is the *same* container OpenUG2 already reads and writes: `ST_CONTAINER_HEADER` is 28,
`ST_PAYLOAD_SIZE` is 54 930, and `ST_PROFILE_FILE_SIZE` is documented in this repo as 54 966
(`src/settings.h`) `[measured]`. `st_container_parse` (`src/settings.c:57`) validates exactly these
fields. In other words the retail PC save and OpenUG2's own profile payload are one and the same
structure, which is the single most useful fact on this page.

The mapping between the two address spaces is one subtraction, and it holds at four independent
offsets, not just one:

| OpenUG2 payload offset (`src/settings.c`) | Retail file offset | Check |
| --- | --- | --- |
| `OFF_NAME = 53761` | `0xD225` | the string `Player`, readable, in a 32-byte slot |
| `OFF_ONLINE = 53793` | `0xD245` | two zero dwords then `01 01 00`, matching the three byte flags OpenUG2 writes there |
| `OFF_INPUT = 53844` | `0xD278` | a Windows-style 16-byte device identifier where OpenUG2 writes a device GUID |
| `file offset = payload offset + 36` | — | 36 = 28-byte header + 8-byte block A |

`[measured]` The setting fields are a different part of the payload from the name, so these are not
four views of one lucky hit. Whatever else is unknown about this format, the retail save and the
payload OpenUG2 already writes share byte-for-byte offsets in the tail region.

Public sources describe the same shape — "SPEED2.EXE saves, 54,966-byte 20CM files"
`[upstream] <https://github.com/hackch/NFSU2-Savegame-Editor>` — which is corroborating context, not
the basis for any offset here.

## 2. The checksum: how it is proved, and the trap in it

Algorithm `[recomputed]`: CRC-32, MSB-first, polynomial `0x04C11DB7`, table-driven, register
complemented on entry and on exit. The entry state is the complement of the covered range's first
four bytes read **big-endian**:

```
r = ~((d[0] << 24) | (d[1] << 16) | (d[2] << 8) | d[3]);
for (i = 4; i < n; i++) r = ((r << 8) | d[i]) ^ crc_tab[r >> 24];
return ~r;
```

So bytes 0..3 seed the register and are *not* fed in again; a range shorter than four bytes has no
defined value and reads as 0. The polynomial and the MSB-first/LSB-first distinction are standard
CRC machinery `<https://en.wikipedia.org/wiki/Cyclic_redundancy_check>`.

Ranges, all three verified on the sample `[recomputed]`:

| Stored at | Covers | Value |
| --- | --- | --- |
| `0x18` | `[0x00, 0x18)` — the first 24 bytes | 0xAFBAF95A |
| `0x10` | `[28, 28 + size_A)` = `[0x1C, 0x24)` | 0xF287C0BB |
| `0x14` | `[28 + size_A, end)` = `[0x24, 0xD6B6)` | 0xBE9FE0FE |

**The trap.** Every integer *field* in this file is little-endian, so the natural guess is that the
checksum seeds little-endian too. It does not. With a little-endian seed only block B matches; the
header comes out 0xB06AE76C and block A 0x49F9658B. Block A's eight bytes happen to be
byte-symmetric, so it *looks* right either way and only the header exposes the error. Reading the
seed big-endian is what makes all three match at once. Anyone reimplementing this should check the
24-byte header first, because it is the range that catches the mistake.

Two independent confirmations `[recomputed]`:
- This repo's already-tested port, `tools/save_inspect.py`, reports the sample as a valid profile
  (`ST_PROFILE_VERSION 0x10d ... -> OK`), and its `st_checksum` reproduces all three values.
- The in-repo check is literally `rd32(buf + 24) != st_checksum(buf, 24)` (`src/settings.c:62`),
  which pins the 24-byte span; an exhaustive prefix search over the sample matched `[0,24)` and
  nothing else.

`[upstream]` The same project describes a checksum over the save
(<https://hackch.github.io/NFSU2-Savegame-Editor/>); we did not rely on it, and we did not read its
implementation.

## 3. Decoded fields

Offsets are file offsets. "Payload offset" is the same field inside block B, which is what
OpenUG2's own payload code addresses (`payload = file offset − 0x24`).

| Field | File offset | Size | Sample | Payload | Confidence | How we know |
| --- | --- | --- | --- | --- | --- | --- |
| Driver name | `0xD225` | 32 bytes, ASCII, NUL-padded | `Player` | 53761 | **high** `[measured]` | Plain readable text, zero-padded in a fixed 32-byte slot. OpenUG2's `OFF_NAME = 53761` (`src/settings.c`) is the same field: 0xD225 − 0x24 = 53761. Two independent readers land on it. |
| Online / privacy block | `0xD245` | 32+ `[measured]` | `00 00 00 00 00 00 00 00 01 01 00 …` | 53793 | **high** `[measured]` | A second independent confirmation of the offset mapping, from a different part of the file than the name. OpenUG2 writes this record at `OFF_ONLINE` (`src/settings.c`): two zero dwords, then `show_player_names`, `bad_connection_warning`, `unk10` as single bytes. The retail save has exactly two zero dwords followed by `01 01 00` — names shown, warnings on, third byte off. Two adjacent fields at three separate offsets all line up, so the payload layouts are not merely similar. |
| Input device records | `0xD278` | records of 52+ bytes | GUID-like 16 bytes then `DES` `00`… | 53844 | **high** `[measured]` | OpenUG2's `OFF_INPUT` record starts with a 16-byte device GUID. At the mapped offset the retail save holds `61 2B 1D 6F A0 D5 CF 11 BF C7 44 45 53 54 00 00` — the trailing `DES` + NULs is a classic Windows `GUID_DEVINTERFACE_*`-style string, i.e. a device identifier in the place one belongs. |
| Bank / cash | `0xA16A` | 4 (unaligned) | 170275 | 0xA146 | **high** `[measured]` | Sits at the head of the career block; magnitude and locality fit a cash total. `[upstream]` also lists a dword here. Unaligned on purpose — see §4. |
| Career stage index | `0xA175` | 4 (unaligned) | 6 | 0xA151 | **medium-high** `[measured]` | One byte past a 4-byte field, so the *offset* is the interesting part: a 0..5 value with 6 stages in the retail career DB (`tools/career_dump.py` reports 6 stages, 224 races) reads as "the last stage". `[upstream]` lists a dword at 0xA175, and its editor's stage field is 0-based. |
| Event entry count | `0xA179` | 2 (unaligned) | 297 | 0xA155 | **high** `[recomputed]` | Self-checking: counting non-empty records in the event table below independently gives 297. A stored count agreeing with a scan is the strongest confirmation available without a second save. |
| Event table | `0xA17D` | 384 slots × 8 bytes | 297 used | 0xA159 | **high** `[measured]` | Fixed-stride array; 297 records then 87 empty slots; the table plus the count field ends well inside the file. Record layout: `u32 id @+0`, `u8 state @+4`, `u16 flag @+6`. States observed: 0 (85), 1 (182), 2 (30). Flags observed: 1, 5. |
| Car record serial | record `+0x04` | 4 | 832212129, 832212130, … | — | **high** `[measured]` | Consecutive across the slots of a table and continuing into the *empty* slots, so it counts allocated slots, not cars. In the garage table it is what proves the table has spare capacity. In the other two tables the values are large and non-consecutive between tables, so `[inferred]` they are per-table slot counters rather than global ids. |
| Car configuration table (saved) | `0x4A8` | 20 slots × 0x430 | 10 used | 0x484 | **high** for the geometry, **medium** for meaning `[measured]` | The span closes exactly: 0x4A8 + 20×0x430 = 0x5868, with zero slack before the next region. A fixed-capacity table whose capacity fills its span is the structural signature of "N configurable slots". |
| **Owned-car (garage) table** | `0x5868` | 5 slots × 0x7F2 | 3 used | 0x5844 | **high** `[measured]` | See §6b. Same record header as the other two tables; three cars then two empty slots. |
| Car configuration table (special) | `0x8026` | 6 slots × 0x434 | 6 used | 0x8002 | **high** for the geometry `[measured]` | Same proof: 0x8026 + 6×0x434 = 0x995E, no slack. Slot 0 and slot 5 name the same car, so these are configurations, not a set of distinct cars. |
| Car identity | record `+0x1C` | 4 | e.g. 0x04FD0522 | — | **high** `[recomputed]` | Resolves to a car folder name for all 19 populated slots across the three tables (18 to an installed car folder); see §5. |
| Car rating | record `+0x08` | float | 144.1 … 333.7 | — | **medium** `[measured]` | A float in a tight, plausible band per car; the same values appear in the statistics table at `0x24` for every resolvable car, so the two regions agree about each car. `[inferred]` that this is the performance rating rather than a price. |
| Statistics table | `0x24` | 32 slots × 0x18, count at `0x4A4` | 31 used | 0x00 | **high** for geometry, **low** for meaning `[measured]` | Count 31 with slot 31 left as the sentinel (`0xFFFFFFFF` index, everything else zero). Slot index `+0x14` is 0,1,2,…30 — a monotonic index. The float at `+8` equals a car record's rating for all 15 resolvable cars. The dword at `+4` is *not* a car-name hash (0/31 hits) `[measured]`, so its identity is unknown. |

`[measured]` 63% of the file is zero bytes, and the name is readable ASCII in the clear. There is no
obfuscation or encryption to defeat — the file is plain, sparse, fixed-layout data.

## 4. Unaligned fields are real, not a mistake

`0xA16A`, `0xA175` and `0xA179` are not 4-aligned, and the values there are consistent (the count at
`0xA179` verifies against a scan of the table that starts at `0xA17D`). So this format legitimately
packs scalars at byte granularity, and 4-aligned "candidate offsets" from any source are only
candidates.

Consequence for any reader: never cast a buffer to a packed struct and never dereference a `uint32_t
*` at these offsets — that is undefined behaviour and will silently misread on aligned-access hosts.
`src/retail_save.c` reads every field through `rs_u32`/`rs_u16_at`/`rs_f32`, which go byte-by-byte
through a bounds-checked `rs_take`. `[measured]`

## 5. Car identity: the repo's own hash

`[recomputed]` The identity dword is a 32-bit hash of the car's folder name:

```
h = 0xFFFFFFFF;
for each byte c of the name: h = h * 33 + c;   /* mod 2^32 */
```

That is byte-for-byte this repository's `ug_hash` (`src/ugui/ugui_util.c`) and `cd_hash`
(`src/career_data.c`) — the same function OpenUG2 already uses to name cars, which is a good
argument that retail used the same convention.

This was found by exhaustive search over the usual family (FNV-1a with its 16777619 multiplier, the
`h*33` variants, seeded and XOR variants, upper-cased and lower-cased inputs). Only this form
matches, and it resolves 15 of 16 slots to installed car folders on the sample. `[recomputed]` The
name is hashed verbatim — case-folded variants were tried and fail. Note that this list of things
that *did not* work is itself the finding; the earlier guess recorded in the task log ("FNV-1a") was
wrong.

The 16th slot's identity matches no installed folder; `[inferred]` it is a car the retail game ships
that this data set does not.

## 6. Career event ids are record ids, not name hashes

`[measured]` Of the 297 event ids, only 7 fall in the range where a name hash would land, and 141 of
them have `id + 1` also present in the table. Runs of consecutive values are the signature of
sequential database record ids. Cross-checks against hashed race names, stage names and mode names
give 0 hits.

`[inferred]` They are row identifiers in the retail career database, which `tools/career_dump.py`
already dumps (224 races, 6 stages). A future resolver could map them by matching ids against that
dump once a key is found; nothing here claims that mapping.

An early probe in this task claimed "224/224 race names matched". That was a probe bug — a dict
keyed by hash silently overwriting collisions, intersected with an over-broad regex capture — and it
is recorded here so the same story is not re-derived. The correction is the point of §6.

## 6b. The owned-car (garage) table — how it was pinned

The region between the two configuration tables, `0x5868..0x8022`, was the last big unknown in this
file: 10 174 bytes, obviously record-shaped, no stride that fit it exactly. It is the **owned-car
list**, and the reason no span arithmetic worked is that the table is *not* full.

The route in was to stop guessing strides and look for the identity dword instead. Scanning the whole
region for dwords that hash to a known car folder name found exactly three hits, at `0x5884`,
`0x6076` and `0x6868`. Their differences are equal — 0x7F2 — and all three sit at +0x1C inside their
record, the same identity position the other two tables use. That gives base `0x5868` and stride
`0x7F2` from the data itself rather than from a fit.

Two independent checks then turn that from a fit into a fact:

- **The serial run continues past the cars.** Record `+0x04` holds 832212129, 832212130, 832212131
  for the three cars — and then 832212132 and 832212133 at the same offset in two further slots that
  are otherwise zero. A real fixed-capacity array with two unused slots at the end, not three
  back-to-back records.
- **The table stops just short of the next region.** 0x5868 + 5×0x7F2 = 0x8022, and the special
  configuration table begins at 0x8026. Five slots exactly fill the gap, leaving four bytes of
  alignment slack, and there is no room for a sixth slot.

`[measured]` All of the above. The sample's garage holds three cars — two of them the same model,
differently set up — so "owned cars" is a count of *slots*, not of distinct models.

`[inferred]` That this table is the ownership list and the other two are configurations. The layout
supports it (the garage records are twice the size, 0x7F2 against 0x430, which fits them carrying
per-car state the configurations do not) and the naming is a reasonable reading of it, but the
semantics of each record body remain unread, so a caller should treat `table` as a label on where a
record came from, not as a proven claim about ownership.

## 7. What is still unknown

| Unknown | State |
| --- | --- |
| Record bodies past the shared `+0x00..0x1F` header | All three car tables share a 0x20-byte header that is now decoded (serial, identity, rating). Everything after it — up to 0x7D2 bytes in a garage record — is unlabelled. This is where visual parts and per-car career state must live, and it is the main remaining gap. |
| Event `state` and `flag` semantics | Three states and two flag values observed on one save. "Races won" is therefore **not** reported; the tool prints the histogram and the entry count instead. `[inferred]` at best. |
| Visual parts (body kits, spoilers, windows, hood) | Car-record payloads are high-entropy. XOR of two records leaves 700 of 1072 bytes zero but with no periodic keystream, so it is not a simple stream cipher; no parts decoding was attempted. The brief asked "if feasible" and it was not feasible from one sample. |
| Garage table capacity beyond 5 | The serial run and the next table's start both stop at 5 slots on this save. Whether 5 is the real capacity or merely what this profile allocated is not distinguishable from one file — a fuller save would settle it, and the reader caps the walk at the measured 5 rather than extrapolating. |
| Statistics table identity (`+0x04`) | 31 distinct dwords, 0/31 matching a car-name hash. Identity unknown. |
| Block A compatibility tag 0x10D | One tag on one save. Whether other retail versions use other tags is unknown, which is why the reader rejects an unknown tag rather than mis-decoding it. |
| Whether these capacities are minima | Capacities (20, 5, 32, 6, 384) are measured on one populated save; nothing here proves them for a fresh one. |

## 8. Importing a retail save into OpenUG2's career save

Implemented in `tools/retail_save_import.c` (§9); the notes below are the design the implementation
follows, kept because they record *why* each decision is the shape it is.

The precondition is already true: block B is byte-identical in shape to the payload OpenUG2 writes
(`ST_PAYLOAD_SIZE` = block B length = 54 930), so this is a *field copy inside one structure*, not a
transcode between formats.

1. **Read, don't adopt.** Load the retail file through a reader like `rs_load`, verify all three
   checksums, and treat the payload as *input data*. Only the fields with a confidence tag of high
   above should be trusted; anything in §7 must be dropped, not passed through. A reader that copies
   the whole payload inherits unknown bytes and gets whatever the engine makes of them.
2. **Rebuild the container, never splice it.** Produce the OpenUG2 profile by writing block A and
   block B fresh and letting the existing container builder fill `0x04`, `0x08`, `0x0C` and all three
   checksums. Hand-editing a copy leaves stale checksums and the game rejects the file; and because
   the header checksum covers only the first 24 bytes while block B's covers the payload, a partial
   update silently disagrees with itself.
3. **Map the three proven scalars first.** Driver name, bank, and stage index are the whole useful
   surface today: name into the profile slot (fixed 32 bytes, NUL-pad — do not rely on the source
   being terminated), bank into the OpenUG2 money field, stage index into the stage counter, with the
   0-based convention checked against OpenUG2's own stage range rather than assumed.
4. **Convert events through the career DB, and pick a policy for the rest.** Retail event ids are
   career-DB row ids, so import means: resolve id → race, keep only ids that resolve, and translate
   `state` into OpenUG2's completion vocabulary once that vocabulary is pinned down. The sane
   migration policy for unresolvable ids is to drop them and say so in the UI, because inventing
   completion for a race the player may not have run is worse than under-reporting progress. Expect
   to lose fidelity here and report it.
5. **Cars come in by identity, not by blob.** Each configuration is keyed by the §5 hash of a folder
   name. Import therefore means: hash the target folder name, look up whether that car exists in the
   OpenUG2 data set, and only then consider copying the record. Since the record body is still
   unknown (§7), the safe first milestone is importing *which cars* the player has, and leaving
   their livery and parts at defaults. Do not copy a 0x430-byte record into a slot on the assumption
   that identical framing means identical content.
6. **Fail loudly, keep the original.** Version tag other than the proven one → refuse with
   "unknown save version". Checksum failure → refuse, naming which range is bad (the reader already
   reports that). Never write to the retail file: import is one-way, and the original should stay
   untouched so a bad import is recoverable.
7. **Test with a second save before shipping any of this.** Every capacity, offset and convention
   here rests on one profile. The cheapest de-risking step available to the project is a handful of
   saves at different career stages, which would settle §7 and turn most `[measured]` rows into
   proven ones.

## 9. Sources

Each fact above carries its own tag; these are the links.

- This repository, primary: `src/settings.c` (`st_checksum`, `st_container_parse`, `OFF_NAME`),
  `src/settings.h` (`ST_CONTAINER_HEADER`, `ST_PAYLOAD_SIZE`, `ST_PROFILE_FILE_SIZE`),
  `src/ugui/ugui_util.c` and `src/career_data.c` (`ug_hash`, `cd_hash`), `tools/save_inspect.py`
  (independent oracle), `tools/career_dump.py` (retail career DB: 224 races, 6 stages).
- A public description of the same file format, used only as context:
  <https://github.com/hackch/NFSU2-Savegame-Editor> and
  <https://hackch.github.io/NFSU2-Savegame-Editor/>. Its field-offset table lists dword fields at
  non-4-aligned offsets, which is why §4 exists; no code or wording here comes from it.
- Standard CRC background (polynomial, bit order, complementing):
  <https://en.wikipedia.org/wiki/Cyclic_redundancy_check>.
- Upstream interest in this capability: <https://github.com/whoismept/OpenUG2/issues/12>.

## 10. Import: what the tool does `[measured]`

    build/retail_save_import RETAIL.SAV OUT-DIR [PROFILE-NAME] [--no-verify]

`OUT-DIR` is an OpenUG2 profile root — the directory the profile layer is pointed at, one
sub-directory per profile — and the result is written where the game's own writer puts it,
`OUT-DIR/NAME/NAME` (`st_profile_path`). Built by `make retail-save-import`. A retail save is user
data: it is never copied into this repository, and the tool opens it read-only.

**What it does.** `rs_load` validates the file; block B is unpacked into an `StProfile`; the state is
written by `st_profile_save`, which rebuilds block A and recomputes the stored total and all three
checksums from the bytes it is given. The container is rebuilt rather than spliced — a hand-edited
copy leaves checksums that disagree with their own ranges, and `st_container_parse` then refuses the
file. Because the header CRC covers only the first 24 bytes while block B's covers the payload, a
partial edit can disagree with itself and still look locally fine.

**The trap in staging, and it is the one that loses data silently.** `st_profile_pack_payload` writes
`p->raw` out and *then* overwrites every region a typed field covers. So a state whose raw bytes were
patched in while its typed fields still held fresh-profile defaults would ship defaults for audio,
gameplay, player, TRAX, difficulty, autosave, online and input — keeping only the regions no typed
field covers, which is most of the career block. `ri_stage` (`src/retail_import.c`) therefore unpacks
the payload first and adopts its name field afterwards, which makes that overwrite a copy of the same
bytes. Confirmed by measurement, not argument: on the sample the profile the game reads back is
byte-identical to the retail file, whole file included.

**What carries over.** All 54 930 payload bytes. The proof is not a three-field spot check: after the
front end loads the profile and saves it again, the payload must still equal the retail block B byte
for byte, and it does (`tools/retail_import_check.c`, 22 checks). That is the check that would fail if
the profile layer rewrote a field it does not understand — and bank and stage live in exactly that
region, which is why they survive a front-end save untouched.

**What it does not carry over.** Nothing is dropped, but nothing new is *interpreted* either. The
career event log (`0xA17D`, 297 stored entries on the sample) travels as opaque payload bytes:
OpenUG2 models one single-player career where retail records two, and the record body past its 8-byte
header is undocumented (§7). Same for the car tables and the statistics table. So the imported profile
preserves a player's data faithfully without translating it into OpenUG2's own career vocabulary —
OpenUG2 has no bank or stage field to put 170275 and stage 6 into, which is why those two travel as
payload bytes at the retail offsets rather than as engine state. Making the engine *read* them is a
game-code change and out of scope here.

**Refusals.** Anything the tool would have to guess at is refused with a non-zero exit and nothing
written: any container defect (bad magic, lying sizes, any of the three checksums), an unknown block A
tag (a real save from a layout this reader does not decode), an empty name, a name the game's own
`st_profile_name_valid` would not accept as a profile directory name, and any collision — a profile
already at that name is never overwritten; pass a different `PROFILE-NAME`. Refusing a 16+ byte
driver name rather than truncating it is deliberate: the profile name is also its directory name, and
a shortened one would appear in the game's list as a different driver with nothing to mark it as such.

**Re-read guard.** The payload is read a second time after validation and checked against the header
and checksums the validation published, so a file replaced between the two reads cannot be imported.

**Exit statuses.** 0 verified import, 2 usage, 3 rejected input, 4 profile already exists, 5 written
but did not read back as written. The last is the one that would otherwise pass unnoticed.

**Checks run.** `make retail-import-check SAV=/path/to/Player.sav` — imports, drives
`fep_create`/`fep_refresh`/`fep_load`/`fep_save` and `st_profile_load` over the result, prints
`name "Player" bank 170275 stage 6` from the loaders and from `rs_load`, and requires the byte-for-byte
equality above. Robustness: 89 malformed inputs (truncations at the boundary lengths plus 60 random
ones, random-byte files including a NUL-free variant, single flipped bytes in header and body, a zeroed
checksum field, a lying total, an unknown block A tag, and the two name-field cases) — all 89 refused
non-zero with nothing written, 8 of them also asserting *which* reason is reported. Truncations and
random files can legitimately be refused by more than one check, so only the refusal and the silence
are asserted there; the crafted cases assert the reason, because a case refused for some unrelated
true reason passes the exit-code rule while testing nothing.
