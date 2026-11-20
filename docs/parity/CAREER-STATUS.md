# Career status screens, magazine and DVD covers (Task AS)

Covers what the retail career awards (magazine and DVD covers), what the `UI_Status_*` family shows,
and how the two connect to the stage requirement byte `req_dvd`. Every claim is tagged: `[data]` =
read out of the game DATA or the OpenUG2 sources; `[inferred]` = our choice where the data does not
say; `[code]` = an OpenUG2 source fact. There is no decompilation in here (`SPEED2.EXE` is never
opened), so no `[recomp]` tag appears.

The `[data]` claims about the award table are reproducible: run

```bash
. $DEV/env.sh
python3 -I tools/career_status_probe.py --data "$OPENUG2_DATA" [--json awards.json]
```

That tool is a second, independent reader of the same container `src/career_data.c` reads (it ports
`find_chunk`/`cd_parse_globalb` rather than trusting it), prints the three tables below, and ends with
21 PASS/FAIL cross-checks; its exit code is the number of failed checks (2 = usage or data error). The
screen maps come from `tools/fng_dump.py --package UI_Status_Career.fng --text-only` and friends.

## 1. Where the cover data lives [data]

`GLOBAL/GLOBALB.BUN`, chunk `0x80034A10` (the career container, first copy at `0x751480`, payload
71344 bytes - the second, smaller copy at `0x762b80` is the demo career), sub-chunk **`0x34A16`**:
**30 records x 64 bytes = 1920 bytes**, 20 magazine covers and 10 DVD covers. Its neighbours are the
tables `career_data.c` already reads: `0x34A11` races, `0x34A12` shops, `0x34A17` SMS (167 x 20),
`0x34A18` stages (6 x 80), `0x34A1D` the SMS name blob. So the cover table is part of the same
container the game reads for career state - not a frontend asset list.

## 2. Award record layout (64 bytes, byte-packed) [data]

`+0x00..+0x1F` name, NUL-terminated ASCII (`STAGE_2_SHOW_1_PICTURE`, `STAGE_4_DVD_3`, ...). The body is
packed from `+0x20`:

| Offset | Type | Field | Values across the 30 records |
| --- | --- | --- | --- |
| `+0x20` | u32 | self hash | distinct per record |
| `+0x24` | u8 | sub-kind | 1 on every DVD row; 1 or 3 on magazine rows - not the condition ordinal, semantics unknown |
| `+0x25` | u8 | stage | 2..5, always matching the record name |
| `+0x26`,`+0x27` | u8,u8 | constant | `0xF4 0x01` in all 30 |
| `+0x28` | u32 | `MAGAZINE_SETUP_<ABBR>` language key | resolves in `English.bin` on 29 rows; the 30th is `ug_hash("MAGAZINE_SETUP_BB_1")`, which is *not* in either language table, but its `_TITLE`/`_BODY` siblings are (see 4) |
| `+0x2C` | u32 | second key | unique per record, resolves in **neither** `English.bin` nor `Labels.bin` - unknown, see 7 |
| `+0x34` | **u8** | cover kind | 3 = magazine, 4 = DVD; `+0x35..+0x37` are 0. Reading this as u32 yields 260 on DVD rows (`04 01 00 00`), which is the trap here |
| `+0x38` | u32 | cover-photo reference | `0x00000000` on all 10 DVD rows, `0x001a076f` on all 20 magazine rows. That value is *not* an asset id: `English.bin[0x001a076f]` = "None" - the retail "no photo" slot value (see 5) |
| `+0x3C` | f32 | condition parameter | the star level on DVD rows (1.0 .. 10.0), 0.0 on magazine rows |

`+0x20` is a hash of the record's own name (`[inferred]` - it is self-consistent and unique, and nothing
else in the data references it).

Two retail text defects sit in this table and are *not* smoothed over: `STAGE_3_SHOW_3_PICTURE`'s
condition sentence says "Stage 5" and `STAGE_5_SHOW_3_PICTURE`'s says "Stage 3" - each record's
sentence names the *other* stage while its own `+0x25` byte and name agree. The pairing below follows
the table, not the sentence. The probe reports both mismatches rather than asserting them away.

## 3. The 30 covers [data]

Titles are `MAGAZINE_SETUP_<ABBR>_TITLE`, conditions are `..._BODY` (the sentence is the condition:
"Magazine cover awarded for winning your Nth World Event in Stage S!" / "DVD cover awarded for
building a N Star Car!").

Magazine covers, in career order (stage, Nth world-event win):

| Stage | Nth win | ABBR | Publication |
| --- | --- | --- | --- |
| 2 | 4th | TUR | Turbo |
| 2 | 8th | SSC | Sports Compact Car |
| 3 | 2nd | SC | Street Car Magazine |
| 3 | 6th | CAE | Car Audio and Electronics |
| 3 | 11th | GTF | GTI Magazine |
| 3 | 18th | H4 | Hot 4's |
| 4 | 3rd | EGT | Elaborare |
| 4 | 7th | MT | Maxi Tuning |
| 4 | 11th | SP | Spoiler |
| 4 | 16th | AM | AutoMaxx Magazine |
| 4 | 20th | STF | Stuff Magazine |
| 4 | 27th | CAF | Chrom & Flammen |
| 5 | 4th | IT | Import Tuner |
| 5 | 9th | SCNORWAY | Street Car Magazine |
| 5 | 16th | GTFIN | GTI Magazine |
| 5 | 20th | AMT | Auto Motor |
| 5 | 25th | SWT | Swiss Tuner Magazine |
| 5 | 28th | SS | Super Street |
| 5 | 32nd | PM | Power Magazine |
| 5 | 34th | ST | Street Tuner |

DVD covers, by star level (`+0x3C`), with the stage that offers them:

| Stars | ABBR | DVD title | Stage |
| --- | --- | --- | --- |
| 1 | BB | Bayview's Best | 2 |
| 2 | FOTF | Four on the Floor | 3 |
| 3 | USZ | Underground Speed Zone | 3 |
| 4 | SD3 | Speed Demons 3 | 4 |
| 5 | MTTM | Modified to the Max | 4 |
| 6 | BW | Burning Wheels | 4 |
| 7 | SAS | Slammed & Stretched | 5 |
| 8 | SFTS | Straight From the Streets IV | 5 |
| 9 | RSU | Racing Street Unleashed | 5 |
| 10 | BB_1 | Blacktop Bandits | 5 |

The condition ordinal is numeric only on DVD rows (`+0x3C`, and it agrees with the `_BODY` prose on all
ten, so the two identities cross-check). Magazine rows carry 0.0 there: their condition exists only as
prose, which is why `classify()` in the probe reads the sentence - one code path, and it gives a
cross-check of the kind byte rather than a guess about it.

## 4. Covers, SMS receipts and the stage requirement [data for the sets, inferred for the pairing]

Each cover has an SMS receipt in `0x34A17`: 20 x `SMS_MAG_(S2|STAGE_S)_SHOW_<k>` at table indices
71-95 and 10 x `SMS_DVD_COVER_n` (indices 98-107) whose `arg` equals the star level and whose
`_SUBJECT` names the same publication as the award's `_TITLE` ("Bayview's Best DVD Cover" etc.). So a
cover has three identities: award record, SMS receipt, language key.

The DVD join needs no rule: it is by value (star level == `arg` == the `_SUBJECT`), and it holds on all
10. That is the model for a settled join.

For the magazines, neither key identifies the condition: the record's name suffix is *not* the ordinal
(`STAGE_2_SHOW_1/2` are the 4th and 8th wins; in stage 4 the suffix runs 1..6 while the wins run
3,7,11,16,20,27), and the receipt names carry no text of their own (all 20 hash to nothing in either
language table; retail fills magazine messages from the generic `SMS_MAG_GENERIC_*` "%s cover
opportunity" family, per `SMS-MAILBOX.md` 4). So the pairing has to be derived, and two candidates were
computed rather than assumed:

- **A** - covers in condition order against receipts in table order
- **B** - covers in award-table order against receipts in table order

**They agree on all 20 rows** - both tables are authored in reverse condition order within each stage,
so the two orders coincide and the join is forced after all:

`SMS_MAG_S2_SHOW_2` = Turbo (4th), `SMS_MAG_S2_SHOW_1` = Sports Compact Car (8th),
`SMS_MAG_STAGE_3_SHOW_4/3/2/1` = Street Car / Car Audio and Electronics / GTI Magazine / Hot 4's
(2nd/6th/11th/18th), `SMS_MAG_STAGE_4_SHOW_1..6` = Elaborare / Maxi Tuning / Spoiler / AutoMaxx /
Stuff / Chrom & Flammen (3rd/7th/11th/16th/20th/27th),
`SMS_MAG_STAGE_5_SHOW_1..8` = Import Tuner / Street Car / GTI Magazine / Auto Motor / Swiss Tuner /
Super Street / Power / Street Tuner (4th/9th/16th/20th/25th/28th/32nd/34th).

The probe asserts that agreement (and that each stage's cover count equals its receipt count: 2/4/6/8
for stages 2/3/4/5), so a data change that breaks the mapping fails the check instead of silently
re-pointing our state.

Per-stage DVD slots and the stage requirement byte (`0x34A18`, `+0x2F`, which is
`CdStage.req_dvd` in `career_data.c`):

| Stage | `req_total` | `req_sponsor` (+0x2D) | `req_url` (+0x2E) | `req_dvd` (+0x2F) | DVD star slots offered in that stage |
| --- | --- | --- | --- | --- | --- |
| 0 | 1 | 3 | 0 | 0 | - |
| 1 | 5 | 3 | 0 | 0 | - |
| 2 | 16 | 3 | 3 | 1 | 1 |
| 3 | 28 | 3 | 5 | 2 | 2, 3 |
| 4 | 40 | 3 | 7 | 3 | 4, 5, 6 |
| 5 | 47 | 3 | 9 | 4 | 7, 8, 9, 10 |

`[data]` The stage's `req_dvd` equals the number of *lowest still-unmet* star levels that the same
stage offers: stage 3 requires 2 and offers 2 and 3, stage 4 requires 3 and offers 4/5/6, stage 5
requires 4 and offers 7..10. `[inferred]` Reading it as "the count of covers at the lowest unmet levels"
is the only reading consistent with both columns; the alternative (any 2 covers from the whole pool)
would make the per-stage pools decorative. Our implementation counts covers whose star level is at or
below the highest level the current stage offers, which coincides with the pool reading on this data.

## 5. Screens: where they live and what they show [data]

| Package | Bundle / chunk | Nodes | Role |
| --- | --- | --- | --- |
| `UI_Status_Master.fng` | `GLOBAL/GlobalB.lzc` `0x79e180` | 50 | Tab host: header, "Stats"/title, Continue hint. Tabs per `CS_*` labels. |
| `UI_Status_Career.fng` | `GLOBAL/GlobalB.lzc` `0x79f180` | 146 | Career statistics: 7 label/value rows x 2 columns, reputation half-star bar, per-stage sliders |
| `UI_Status_Region.fng` | `GLOBAL/GlobalB.lzc` `0x7a0d00` | 44 | Per-region progress: 5 label/value rows |
| `UI_Status_DVD.fng` | `GLOBAL/GlobalB.lzc` `0x7a1800` | 81 | DVD cover list: 4 cover panels + "Not Available" |
| `UI_MagazineSelect.fng` | `FRONTEND/FrontB.lzc` `0x4b1f00` | 94 | Magazine list: cover, name, body, player name, bank, View/Help hints |
| `UI_MagazineView.fng` | `FRONTEND/FrontB.lzc` `0x4b3c80` | 9 | Cover viewer: `U2_magazine_texture.tga` frame strips + Back button |
| `UI_MagazineBack.fng` | `FRONTEND/FrontB.lzc` `0x4b1280` | 5 | Cover back page |
| `UI_MagazineReward.fng` | `FRONTEND/FrontB.lzc` `0x4b1680` | 16 | Bank reward for a cover + Continue |
| `UI_Menu_Asset_Reputation.fng` | `FRONTEND/FrontB.lzc` | 28 | Reputation asset popup ("Visual Rating"), shared by status screens |

Text nodes carry an "SH" label hash that `ug_strtab_or` substitutes at draw time, so the authored
`sample` is a placeholder and the `english` column is what the node shows. The label identities of the
status family are `CS_*`, `CSTATISTICS_*`, `RSTATISTICS_*`, `DVDSTATISTICS_*`, `DVD_SELECT_HEADER`,
`MAGAZINES_TITLE`, `MAGAZINE_SELECT_HEADER`, `MAGAZINE_TITLE`, `DVD_NOT_AVAILABLE`, `VISUAL_RATING`
(the families are enumerated in `English.bin`/`Labels.bin`; the full label list of every node we touch
is in `fe_status.c`/`fe_magazine.c` comments). The value nodes have **no** label at all - they are
runtime `text_override`s, and their samples give the format retail uses:

| Node (package / name hash) | Sample | Meaning |
| --- | --- | --- |
| `UI_Status_Region` `0x317ad6f2` | `120.00%` | region completion percent (`RSTATISTICS_COMPLETION`) |
| `UI_Status_Region` `0x317ad6f3/4/5` | `XX/XX` | sponsor / URL / DVD-cover wins vs required |
| `UI_Status_Career` `0xa148528a..90` | `999,999` | 7 statistic values (right column) |
| `UI_Status_Career` `0x566bf789..8f` | `Region 1`, `Hidden shop discovered` | 7 statistic labels |
| `UI_Status_DVD` `0x42e73d71` | `Not Available` | `DVD_NOT_AVAILABLE` when the cover is unearned |
| `UI_Status_DVD` `0x2734fb0e/f/f0/f1` | `DVD Cover #1..4` | `DVDSTATISTICS_TITLE` "DVD Cover #%d %$.1f Star Car" |
| `UI_Status_DVD` `0xb62767f2/3/4/5` | `Achieve 1.5 star rating` | `DVDSTATISTICS_DETAILS` "Achieve %$.1f star rating" |
| `UI_MagazineSelect` `0x3554deb1` / `0x9e302291` | `mag body` / `mag name` | the selected cover's prose and publication |
| `UI_MagazineSelect` `0xeb406fec` / `0xeb3a688a` | `PLAYER NAME` / `$999999999` | cover-mockup name and bank |
| `UI_MagazineReward` `0xb8a7c6cf` | `WWWWWWWWWW` | the bank reward amount |

Retail's own hint strings place the family in the world: `ENGAGE_TIP_CAREER_PROG_BODY`
(`0x22c71a87`) "Press the Career Status key to find information relating to your overall performance..."
and `ENGAGE_TIPS_REWARDS_BODY` "You can view DVD covers and your current sponser by accessing the View
Rewards menu from your Garage", plus `UI_CRIB_SHOW_MAGAZINES` / `UI_CRIB_SHOW_DVDS` crib entries.
`[code]` `UI_CareerCrib.fng` is not implemented in OpenUG2, so the crib entry point cannot be wired
from here; the Status master opens from the career route the frontend already has and the two select
screens open from it. `[inferred]` Routing choice; the retail key binding itself is not recoverable
from data.

### The magazine cover face [data + inferred]

`[data]` Cover artwork ships in `FRONTEND/MAGAZINES_STREAMING_LOW.bin` (28 textures) and
`MAGAZINES_STREAMING_HIGH.bin` (124): texture packs (chunk `0xB3300000`, slot variant, 512x512 DXT,
keys only - no names, so no key can be derived from a publication name). They hold the cover *layers*:
flat backdrops, cut-out model photos, and one text overlay per cover (masthead, headlines, barcode,
frame) in the top-left 336x432 texels with alpha around it; every publication has two overlay variants
at consecutive keys. `UI_MagazineView.fng` draws the `U2_magazine_texture.tga` alias in five images (a
placeholder glyph in the shipped bundle; retail swaps the streamed texture in). Earlier revisions of
this document claimed no art existed; that was wrong.

`[inferred]` The overlay keys were identified by decoding the overlays and reading the masthead, one
per career cover (`mag_art[]` in `src/fe_magazine.c`, first variant of each pair). Which backdrop and
model photo retail composes behind an overlay is not recorded anywhere found (the award table's photo
word is the "None" language key), so the face is the real overlay over a flat backdrop chosen for
legibility. The reader centre image and the select carousel's centre slot (top 2:1 band) show it; the
car render stays as the fallback when a cover has no art. Open: backdrop and model composition, and the
second overlay variant (likely a regional or inner page).

## 6. What is *not* in the data (searched, absent) [data]

- **No star-rating table.** No chunk, language-key family (`*_STAR*`, `*_RATING*` beyond the
  `DVDSTATISTICS_*`/`VISUAL_RATING` labels), or FNG resource names a car's 1..10 star level. Retail's
  strings describe the mechanic ("The body shop is a great place to improve the look of your car and
  increase your visual star rating", `LOADING_BODY_SHOP`; "Increase the amount of bank that you earn
  for each magazine cover by increasing your car's star rating", `ENGAGE_TIPS_MAG_BODY`) without
  publishing a formula. `[inferred]` Our `cr_star_rating()` derives the level from the parts/paint
  counts we already persist (TLV tag 7) and is calibrated so the ten DVD thresholds are reachable
  across stages 2..5.
- **No per-cover car identity, no backdrop/model pairing.** The award table stores no car or photo
  asset; the cover layers live in the MAGAZINES_STREAMING packs (see above).
- **`+0x24` sub-kind** and the **`+0x2C` second key** are unresolved; see 7.

## 7. Known unknowns [data gaps]

1. `+0x2C` second key: unique per record, resolves in neither language table, and no other byte of the
   record hashes to a language key (brute-forced at every offset 0x00..0x3C). Plausibly a sound/voice or
   photo-slot id. Nothing on our screens needs it.
2. `+0x24` sub-kind: 1 on every DVD row, 1 or 3 on magazine rows, uncorrelated with the condition. The
   `SMS-MAILBOX.md` 4 `flag` byte splits the same 28 magazine/unique messages 14/14 for the same
   generic-text choice, which is the best available hint at what this bit drives; not asserted.
3. Retail's rule for choosing `SMS_MAG_GENERIC_*_1` vs `_2` (already open in `SMS-MAILBOX.md` 4) is the
   same open question as item 2 seen from the other table.
4. The status screens show more statistics than the award table can feed (cars unlocked, parts
   unlocked, hidden shops, bank, spent-on-car). Those come from career state `career.c` already
   tracks; the ones that need new state are the two cover counts and the per-stage cover lists, which
   is what TLV tag 11 adds (see `TASK-AS-LOG.md`).
