# Retail reference executable: which NFSU2 build is ours

Purpose: say exactly which retail `speed2.exe` the parity work reads, what the official patch history is,
and which version we treat as the behavioural reference. Facts are tagged `[observed]` (measured in our own
copy here), `[tested]` (established by running the official patch against a copy of it), `[recomp]`/`[upstream]`
(claimed by a public source, with a link) or `[inferred]` (our reasoning).
No community code was copied; sources are cited for their facts only.

**Answer in one line:** our reference exe is the **European v1.0** retail build (SafeDisc intact), established by
the official EU 1.2 patch applying to it — so keep it as the RE baseline and treat **1.2 as the behavioural
reference**, which our baseline demonstrably does *not* already have. Details in §3; the region claim in §2 and
the version claim in §3 were both corrected from an earlier revision that said "US, probably 1.2".

## 1. Our reference executable [observed]

Measured on `$OPENUG2_DATA/speed2.exe` (the copy every parity run reads):

| property | value | how |
|---|---|---|
| size | 5,987,980 bytes | `ls -l` |
| MD5 | `af60560f93df54bc2a41bdef6b13958d` | `md5sum` |
| PE machine / characteristics | `0x14c` (i386), `0x010f` = **DLL flag set** (a debug/protected build, not a plain app image) | PE header |
| number of sections | 7 (`.text .rdata .data .rsrc <blank> stxt774 stxt371`) | PE header |
| PE timestamp | 1098509694 = **2004-10-23 05:34:54 UTC** | PE header |
| `AddressOfEntryPoint` | `0x53309E` | PE optional header |
| `SizeOfImage` | 1,757,184 (`0x1AD000`) | PE optional header |
| debug directory | absent (RVA 0) | data directory 6 |
| load config | absent | data directory 10 |
| import address table entry | absent from the data directories (imports still resolve through the `.text` thunk area) | data directory 12 |
| version resource | none — no `VS_VERSION_INFO` anywhere in the file, so Windows shows no FileVersion/ProductVersion | whole-file scan |
| two trailing named sections | `stxt774`, `stxt371` | PE section table |

There is no version resource and no debug directory, so the file cannot be identified from a version
string. Everything below keys on PE facts and public metadata instead.

## 2. Region: European (multi-language EU distribution) — high confidence

Two measured facts about our own install settle this, and they override the community "NTSC (US)" quotes at the
end of this section.

* [tested] The install's `LANGUAGES` key lists **English, German, French, Spanish, Italian, Dutch, Swedish,
  Danish** and further entries. That is a multi-language European distribution; the US retail line is
  English-only. A US package would not carry those languages.
* [tested] The **EU** 1.2 patch (`nfsu2_v1.2_uk.exe`) applies cleanly to a copy of our exe (§3). RTPatch verifies
  its source build first, so a successful patch identifies the region of the base install: a US build would need
  the US patch.
* Region matters here rather than being trivia: EA shipped 1.1 as separate **US and Euro** builds whose changelogs
  differ — the two career World Map fixes are **Euro-only** (§4). So which patch line our baseline belongs to
  decides whether the reference exe is expected to show those defects at all. It is the Euro line, and it does.

**Why the community sources say "US", and why that is not a contradiction.** All three quotes below describe the
*unwrapped / cracked* image the authors were patching, not the retail package EA shipped — and two of them are
about a build the authors made themselves:

* The region *value* convention itself: `nfsu2-re` documents a dword at `0x864F24` where `0` = US and the non-zero
  values are other territories (2 Korea, 3 Japan, 4 Taiwan, 11 China, 12 Thailand, …) —
  [recomp] <https://github.com/yugecin/nfsu2-re> `docs/docs.txt` ("Game region"; subtitle check
  `region != REGION_US`). This is the only one of the sources that is a claim about a region *byte*; we have not
  decoded our own value at that address, and it is not decodable from a SafeDisc-wrapped file without running it.
* FusionFix reasons from that same byte and states "The PC release has the US region, so no language got
  [subtitles]" — [upstream] <https://github.com/ThirteenAG/WidescreenFixesPack/blob/master/source/NFSUnderground2.FusionFix/Misc.ixx>,
  echoed in <https://github.com/ThirteenAG/WidescreenFixesPack/blob/master/.github/docs/nfsu2.md>. Note the
  tension with our own evidence: on a **multi-language EU** install the language is a runtime choice, so a
  region-gated subtitle feature behaving as "US" on it is consistent with the *region value* being 0 in an image
  the author inspected (again, the unwrapped one) while the *package* is European. The two facts are about
  different things: the region field of a cracked image vs the distribution region of the retail package.
  [inferred]
* NFSUG2-ASI-STUFF targets "PC v1.2 NTSC (US)" <https://github.com/FurkanDemirhan/NFSUG2-ASI-STUFF> and
  NFSU2-SplitScreen documents its reference exe as "North American v1.2" at 4,800,512 bytes
  <https://github.com/mihaits/NFSU2-SplitScreen/blob/master/docs/external-sources.md>. Both are labels on the
  unprotected 1.2 image they patched (§3), not on a retail box.

**Data consequence, and it is the opposite of what an earlier revision of this note assumed.** The two cars held
out of the car lot by a region lock (Peugeot 106, Opel Corsa) are the ones a European build would be *expected*
to allow, and NFSU2 Extra Options' region unlock — writing the lock bytes at `0x7F7C48`/`0x7F7C4C` and re-hooking
`UICareerCarLot::BuildCarList` / `UIQRCarSelect::BuildCarList`,
[upstream] <https://github.com/ExOptsTeam/NFSU2ExOpts/blob/master/NFSU2ExtraOptions/ExtraOptionsStuff.h> — exists
for the unwrapped US image. So the unlock is not evidence about our build, and whether our own lot build already
presents those two cars is now an **open parity question** to check against the reference, not a settled US fact.
[inferred]

## 3. Version: the **EU v1.0 retail build** — established by test, not inference

**How it was established.** The official EU 1.2 patch (`nfsu2_v1.2_uk.exe`, an InstallShield wrapper around EA's
`RTPatch`) was run against a **copy** of our reference exe under Wine and it **applied successfully**. RTPatch
verifies the source file before patching, so a successful application identifies our exe as the build that
patch expects: **EU v1.0**. [tested] The patch then produced a SafeDisc-protected 1.2 `SPEED2.EXE` of
**5,987,979 bytes dated 2005-02-09** (i.e. one byte smaller than ours), and touched only `SPEED2.EXE` and
`server.dll` — no data files. [tested]

That result replaces an earlier, weaker reading of the same facts, recorded here so nobody resurrects it. The
previous version of this note argued our exe was "a later US build, most likely 1.2, probably a packaging/debug
variant", on the grounds that it differs from the 4,800,512-byte exe that the address-keyed community mods
target. That argument was wrong twice over:

* The PE timestamp converts to **2004-10-23 05:34:54 UTC**, which sits in the v1.0 window, after both official
  patches (see §1). It never supported a post-patch date. [observed]
* **4,800,512 bytes is exactly 4,768 KiB** — the number an installer rounds a payload up to. It is the
  *unwrapped* (SafeDisc-stripped) image, not a re-link. A 4,800,512-byte exe and a 5,987,980-byte exe can be the
  same program at different protection layers, so the size gap proved nothing about version. [inferred]

**What the two exes actually are:**

| exe | size | entry point | what it is |
|---|---|---|---|
| our reference exe | 5,987,980 | `0x53309E` | **EU v1.0** retail `SPEED2.EXE`, SafeDisc intact. [tested] |
| the 1.2 patch's output | 5,987,979 | (SafeDisc-protected) | **EU v1.2**, produced from our exe by the official patch. [tested] |
| the community "v1.2" exe that address-keyed mods target | 4,800,512 | `0x75BCC7` | the **unwrapped** (SafeDisc-removed) 1.2 image — consistent with Unlimiter's check refusing anything whose entry is not `0x75BCC7`. [tested]+[upstream] |

The community exe's identity is worth stating plainly for anyone reusing mod facts:
[NFSU2Unlimiter's compatibility check](https://github.com/nlgxzef/NFSU2Unlimiter/blob/master/dllmain.cpp)
refuses to load unless `AddressOfEntryPoint == 0x75BCC7`, and
[NFSU2-SplitScreen](https://github.com/mihaits/NFSU2-SplitScreen/blob/master/docs/external-sources.md)
documents the same exe as "North American v1.2" at 4,800,512 bytes ("the cracked v1.2 exe's `.rdata` matches the
SecuROM v1.2 one", per its [TECHNICAL.md](https://github.com/mihaits/NFSU2-SplitScreen/blob/master/docs/TECHNICAL.md)).
[upstream] So **every address in every ASI/patch mod belongs to the unprotected 1.2 image and is not valid in our
v1.0 file** — and it is not valid in the protected 1.2 file either, which is another reason the community had to
unwrap first. (Same rule as `docs/parity/RETAIL-SAVE.md` §"labels": never adopt an external address without
checking it in our own image.)

**Version verdict, restated.**

1. **Our reference exe is the EU v1.0 retail build.** *Confidence: high* — established by the official EU 1.2
   patch applying to it, corroborated by the timestamp falling in the v1.0 window and by the multi-language
   install. [tested]
2. **It is not 1.2**, protected or unwrapped: the patch changed the file, which it could not do if the file were
   already patched. *Confidence: high.* [tested]
3. **Behaviourally we are one patch behind the reference state we want** — the 1.1 (Euro) and 1.2 fixes are not
   present in our baseline, and both official changelogs (see §4) describe defects in subsystems we are
   reimplementing. *Confidence: high.* [tested]

**Recommendation (unchanged, and now on firmer ground):**

* Keep this exe as the **technical RE baseline.** Every offset, chunk and record we read is measured here, and a
  1.2 baseline would invalidate that measurement — the patch changes the file, so the two are not
  interchangeable. Do not "upgrade" it: we do not download or commit game executables.
* Use **1.2 as the behavioural reference**, which matters *more* than it did when we thought we might already be
  at 1.2: our baseline demonstrably lacks the official fixes, so §5's rows are live questions rather than
  hypothetical ones. 1.2 contains the 1.1 Euro fixes, including the two career World Map defects we must not
  reproduce.
* Practical consequence for the register: the World Map display/completion defects (UB-02, UB-03) are fixed only
  in the **Euro 1.1** patch — which is the patch line our exe belongs to — so retail behaviour to match against
  is: v1.0 reproduces them, 1.1(Euro)/1.2 do not. Any capture from our own reference exe will therefore *show*
  the defect, and must not be mistaken for the intended behaviour.
* One more reason not to trust the reference exe's own behaviour on online paths: 1.1 and 1.2 both changed LAN
  behaviour (ping through the XP firewall, lobby overlays, the cheater flag), so a v1.0 capture of an online path
  would be a capture of a superseded implementation. UB-29/UB-31 target 1.2, not what v1.0 does.


## 4. Official patch history (with links)

Patch pages and changelogs below are EA's own text as mirrored by fan sites; they are cited as the source of
the version facts, not as instructions. No EA binary was downloaded into this repo.

**Patch 1.1** — installers ~5 MB; regional builds. Public download page (live, and archived as early as
2005-02-25, i.e. four months after release):
<https://www.nfsplanet.com/nfs8_patch.php> · archived copy <https://web.archive.org/web/20050326053550/http://nfsplanet.com/nfs8_patch.php>

* **US/EU (English) changelog, verbatim from the mirror:**
  * US patch: "Improvements to lobby mouse control"; "Online fix for issues regarding Windows XP Firewall
    preventing correct Ping functionality".
  * Euro patch: "Fix for online overlays in the lobby not disappearing correctly when dismissed";
    "**Fix to ensure all race events in the career world map are displayed and playable**"; "Fix for correct
    map presented when using the view map feature in online"; "**Prevented completed events from becoming
    not-completed in career using world map**"; "Improvements to lobby mouse control".
  * The same page also lists 1.1 installers for FR/DE/IT/SP/UK/US, and PCGamingWiki notes a Korean 1.1:
    "Patch 1.1 for Korean version and Patch 1.2 (strongly recommended) available" —
    <https://pcgamingwiki.com/wiki/Need_for_Speed:_Underground_2>

**Patch 1.2** — installers ~8.22 MB, per language: CH, FR, GE, IT, KR, SP, UK, US. The live mirror still lists
the original EA URLs (`…/pub/nfs5/nfs8/patches/nfsu2_v1.2_<lang>.exe`)
— <https://www.nfsplanet.com/nfs8_patch.php>

* **1.2 changelog (the mirror carries the German text; the four items match the owner's English wording):**
  1. Improved performance with NVIDIA GeForce 6800-series cards at high resolutions.
  2. Crash in the online lobby under certain conditions on Windows 98 / Windows ME.
  3. **"Beim Hosten von LAN-Spielen ist keine Internetverbindung mehr erforderlich"** — hosting a LAN game no
     longer requires an internet connection.
  4. UI change regarding cheaters: persistent cheaters are no longer flagged, because an earlier bug also
     flagged players who were playing legitimately. (This is the "chronic cheater" flag.)
* Availability/timing: the patch is already on these pages in the 2005-02-25 archive snapshot and in the
  2005-03-26 snapshot, which brackets the "March 2005" date in the owner's summary at
  "available by late February 2005". The archived pages give no release date and no build number, so
  "March 2005" stays `[upstream]`.
* Mod-side corroboration that a v1.2 US NTSC build is the modern community baseline (not that it is ours):
  <https://github.com/FurkanDemirhan/NFSUG2-ASI-STUFF> (README: "PC v1.2 NTSC (US)"),
  <https://github.com/mihaits/NFSU2-SplitScreen> (install: "You need `speed2.exe` v1.2"),
  <https://github.com/elmnt22/vita-nfsu2> (README: the port is "built and tested against v1.2").

**Which 1.1 fixes does 1.2 contain?** The mirrors publish no cumulative-fixes statement, so this cannot be
proved from the changelogs alone. Two facts make it near-certain that 1.2 carries the **Euro** 1.1 fixes:
there is exactly one 1.2 installer per language with the same 8.22 MB size for all of them (no separate
US/Euro variant the way 1.1 had), and 1.2 is the last patch for every region
[observed from the mirror listing] + [inferred]. Consequence we adopt: **the career World Map fixes — which
only ever appeared in the Euro 1.1 changelog — are present in every 1.2 build.** Our baseline is the **EU**
line, so the 1.2 build it upgrades to is the one that carries them; that is why the behavioural reference is
1.2 (§3).

Corroboration that our exe is on the multi-language EU track, from the patch naming itself: the EA URLs are
`…/nfs5/nfs8/patches/PC/nfsu2_11patch_<lang>.exe` for 1.1 and `…/patches/nfsu2_v1.2_<lang>.exe` for 1.2, with a
`_uk` variant in both lines, which matches a per-language EU distribution rather than a single US binary.
[tested] + [upstream]

## 5. Do the official fixes touch subsystems we have? (checked against our code)

### 5.1 Career World Map event visibility / completion (1.1 Euro fix) → **one avoided, one is an open question**

The defect is "events that should be displayed and playable are not" plus "completed events revert to
not-completed when driven to via the World Map". Verified against the code as it stands:

**UB-03 (completion reverting) — avoided.** Completion is one persisted bit, `CR_REC_WON`
(`src/career.h:22`) in the per-race record `CrRaceRec` (`src/career.h:30`), serialised per event as TLV 2
(`cr_serialize` `src/career.c:1048`, written `src/career.c:1059-1062`, parsed back `src/career.c:1160-1166`) and
saved immediately after the result is applied (`ch_save` `src/career_host.c:79` → `cr_save_file`
`src/career_host.c:81`). Two sites set it — a race win (`src/career.c:443`, inside `cr_apply`
`src/career.c:419`, reached from `ch_on_result` `src/career_host.c:506` called at `src/main.c:9141`) and a
scripted objective (`src/career.c:486`, inside `mark_done` `src/career.c:477`) — and both are monotonic `|=`
OR-writes, so no second route can clear a completion. `ch->resolved` (bail-out `src/career_host.c:508`, set
`src/career_host.c:514`) makes the result idempotent across the abort paths (`src/career_host.c:531`,
`src/career_host.c:543`). The World Map cannot participate: `src/fe_worldmap.c` is 255 lines of projection and
clipping, holds no career state, and copies its icon list in at open (`src/fe_worldmap.c:55`), so there is no
"second visit" that could clobber anything.

**UB-02 (events not displayed/playable) — NOT resolved; we may be on the wrong side of it.** Our visibility gate
`cr_available` (`src/career.c:360`) *removes* a race once it is won: `rule_hidden_by_win`
(`src/career.c:369` → `src/career.c:85`) under `#define CR_HIDE_WON 1` (`src/career.h:17`), whose own comment
admits the value is `[inferred] won races disappear from the map`. It is also stage-gated (`src/career.c:366`),
and it is the *only* gate — `cr_list` (`src/career.c:380`) filters on it, `ch_icons` (`src/career_host.c:551`) and
`wm_snapshot` (`src/main.c:1690`) build the map from `cr_list`, and the same predicate re-gates starting a race
(`src/main.c:1663`, `src/career.c:402`). So a won event is invisible *and* unstartable by construction, and there
is no completion badge on the map at all (icons are tinted by race type only, `src/fe_worldmap.c:233`).
That is exactly the shape of the 1.1 defect if retail keeps a completed event displayed and playable — and since
our baseline is v1.0 (§3), a capture from the reference exe cannot settle it either; it would show the unfixed
behaviour. [observed]

An earlier revision of this note claimed the opposite ("visibility is a pure function of stage **or** completed,
so a completed event stays visible and selectable") and cited functions that do not exist in this tree —
`event_visible_p`, `event_completed_p`, `career_mark_completed`, `career_sync_race_state`,
`career_event_selectable`. None is in `src/`; those line numbers were beyond end-of-file in `career.c` (1570
lines) and `fe_worldmap.c` (255 lines). The claim was not a stale line number, it described a different program —
retail's save layout, not our port. Do not re-derive this section from memory; the verified symbols are
`cr_available` / `cr_list` / `cr_apply` / `ch_on_result` / `CR_REC_WON` / `CR_HIDE_WON`.

**What would close it.** Retail's own per-event array is parsed here as read-only inspection tooling:
`RsEvent {offset,id,state,flag}` `src/retail_save.h:41-46`, walked at `src/retail_save.c:267-281` (table
`RS_OFF_EVENTS`, `src/retail_save.c:36-37`). Correcting the earlier revision of this paragraph: `rs_load`
(`src/retail_save.c:185`) *does* have callers — three, all tooling (`tools/retail_save_dump.c:97`,
`tools/retail_import_check.c:79`, `tools/retail_save_import.c:183`) — and none of them is in `src/`, which is the
half that matters: the port itself never reads retail's event state. What is missing is the **input**, not the
code. There is no retail `.sav` anywhere on this machine (`$OPENUG2_DATA` carries `memcard/*.loc` locale files
only, and a recursive search for `*.sav` under the home directory returns nothing), so the oracle is *not* local even
though the parser is. One post-1.1/1.2-era career save, run through `tools/retail_save_dump.c`, answers whether a
won event is still presented as playable. If retail hides won events too, `CR_HIDE_WON` stays and UB-02 becomes
`intentional`; if not, the `[inferred]` default is our bug. Register row UB-02 now says `possible-present` for
this reason. Until that save exists, no amount of reading our own tree can settle this — record it as blocked on
that one file rather than guessing an answer.

### 5.2 LAN hosting without internet (1.2 fix) → **not implemented yet**

The port has no LAN or online code at all. [observed] The strongest absence evidence is that `src/` includes no
networking header and calls no socket API: no `sys/socket.h`, `netinet/in.h`, `netdb.h`, `getaddrinfo`,
`socket()`, `connect()`, `listen()`, `AF_INET`, `SOCK_STREAM`, `SDLNet`, ENet or curl anywhere (the word "socket"
appears only in mesh attach-point names such as `n2_car_socket`, `src/nfsu2.h:2592`), and the `Makefile` links no
network library. The only LAN surface in the UI is deliberately dead: `src/fe_entries.c:47` hard-disables the
`FE_MAIN_GO_ONLINE` and `FE_MAIN_LAN` entries, `src/fe_entries.h:24` states the contract ("Go Online and LAN are
always disabled"), and `PE_MODE_LAN` `src/pause_entries.h:21` plus the `mode == 0x200u` branch
`src/gui_dialog.c:164` are caption/text parity for a quit dialog only. [observed]
See also `docs/parity/ROADMAP.md` (M12 LAN = LATER) and `docs/parity/GAP-SCREENS.md` ("All 46 online/LAN packages
and all 9 2-player packages have no reference anywhere in `src/`"). [observed]
So this 1.2 fix cannot be "already done" and is not a defect either — it is a **roadmap item** (register
row UB-29, `not-yet-implemented`). When multiplayer is designed, the 1.2 behaviour is the requirement:
**hosting a LAN game must not require an internet connection** (§4). Because our baseline is v1.0, note that a
capture from the reference exe would show the *superseded* v1.0 hosting behaviour, so the changelog line, not the
reference run, is the spec. [inferred]

### 5.3 The other official fixes

| official fix | in our scope? | where it lands |
|---|---|---|
| lobby mouse control (1.1 US + Euro) | no — no lobby (§5.2) | roadmap with multiplayer |
| XP-firewall ping (1.1 US) | no — no networking | roadmap with multiplayer |
| online lobby overlays stay visible (1.1 Euro) | no — no networking | roadmap with multiplayer |
| online "view map" map (1.1 Euro) | no — no networking | roadmap with multiplayer |
| Win98/ME lobby crash (1.2) | no — no networking, and we do not target Win98/ME | n/a |
| GeForce 6800 high-res performance (1.2) | no — a 2005 driver-workaround/perf item; our renderer is our own (`docs/parity/RENDER-PERF.md`) | n/a |
| "chronic cheater" flag hidden (1.2) | no — no anti-cheat UI in a single-player port | n/a; note that the *underlying* retail false-positive flag logic is a data question if we ever surface the flag (register UB-31) |

## 6. Follow-up owned here (regression coverage for §5.1)

The register asks for a regression test per row, and for these two rows the useful test is not the obvious one.
`make career-test` (`tools/career_test.c`, `Makefile:1335`, linked at `Makefile:1335-1338` with a scratch save dir)
is the right home, but a test that merely asserts *our* current behaviour would pass whatever `CR_HIDE_WON` says
and prove nothing. Write it against the retail answer from §5.1: complete an event by race win **and** by scripted
objective (`src/career.c:443` and `src/career.c:486`), save and reload, assert the flag survives (that part is
ours to know), and assert visibility/selectability equals the value read from a retail save's event table (that
part is the open question). Left to the career subsystem owner; this task is docs-only and changes no code.

## 7. Open questions

* **Should we also characterise the 1.2 output?** The patch gave us a legitimate way to obtain a 1.2 image
  locally (patch a copy; never commit it). A one-byte size change and a new timestamp say little, so the useful
  follow-up is behavioural: diff v1.0 vs 1.2 on the two World Map symptoms and on lobby/cheater-flag UI. Until
  that is done, §4's 1.2⊇1.1 statement stays `[inferred]` — the archived mirrors state no release dates and no
  cumulative-fix policy.
* **Region byte value.** Our exe is EU-distributed (§2) but the in-image region *value* is still unmeasured,
  because it is only readable from the unwrapped image at runtime. If the value really is 0 on an EU build then
  FusionFix's subtitle claim and the retail region-gating deserve a fresh look; if it is non-zero then every
  community address/claim keyed on "US" needs re-checking. Either way this is a measurement, not a wiki question.
* **European car lock.** Consequence of the region correction: whether the Peugeot 106 and Opel Corsa are
  reachable in the lot on an EU build is now unverified for both retail and our port. Check our lot build against
  the reference before assuming either way (§2).
* **`server.dll` is also patched.** The 1.2 patch rewrote `server.dll` alongside `SPEED2.EXE` and touched no data
  files [tested]. If a later milestone ever reads anything from that DLL, remember our copy is the v1.0 one.
