# Play on the local network (M12)

The original has its own LAN mode: menu entry, about 46 packages shared with online, game mode 0x200, its own quit texts. Its packets are
not reproduced: a mixed game with the original is not a goal. [port choice]

## Design
- `src/lan.c`: up to six players in URL, four otherwise (three on Drag 4402), one hosts. IPv4 UDP on port 23017. No server, no internet, no account.
- The host answers a search on the local network. A player can also type the host's address (`lan_ask`).
- Every state packet carries the sender's whole state (name, car, body paint, ready, loaded, last pose, finish or failure). A lost packet is replaced by the next one.
  Clients talk to the host only; the host sends everybody's state to everybody: 10 times a second in the lobby, 30 in the race.
- Course: lobby, host starts (ten second room countdown if anyone is unready), loading, countdown when the slowest has loaded,
  race, results when all are done, lobby. Protocol version 12 carries the room countdown in MSG_ALL's milliseconds field while in
  LAN_LOBBY; MSG_KICK carries the recipient's identity. It also carries event kind for catalogue-independent capacity and distinguishes Drag failure reasons (see below). Both peers must use version 12.
- Each machine drives its own car and shows the others at the same race tick, between their last two poses or at most a quarter second
  beyond them. Nobody can move another player's car.
- Five seconds of silence remove a player. If the host leaves, the game ends for all.
- Everything read is checked: length, number ranges, finite floats, printable names, game number, player's secret, sender address.
  This stops accidents and strangers' packets; it is not protection against a listener on the same network.

## Test
`make lan-test`: five sessions in one process over loopback through the whole course, a full game, a silent player, the host leaving, and
200,000 damaged packets, and the search address by address.

For socket-free protocol checks, compile `tools/lan_test.c` with `src/lan.c`, `-DLAN_TEST -Isrc -lm`, then run with `--no-sockets`.
This covers new-field round trips and host relay, byte endpoints, dropped/repeated/reordered event packets, counter wrap, malformed
strengths/flags, truncated poses and the maximum-size snapshot. Password, Filter and chat checks are described below. `opponent-sound-test` with installed data also checks transmitted
engine targets retain opponent attenuation and player two retains its local level. The socket-based suite must be run separately.

## In the race (`src/lan_race.h`)
Another player takes an opponent slot, as player two does in split screen; the slot's pose comes from `lan_sample`. The grid follows the
player numbers, so every machine works out the same one. Nobody leaves the grid before the host's common start. Places and times
come from the race tick at which each car finished, so all machines agree on the winner. A failed player is placed after finishers and before those who quit, and shown as DNF. A player who goes silent is out of the race.
During the race each machine's clock is the time since the common start, at any frame rate and with a menu open; finishes and names
stay when a player leaves afterwards. Tried 2026-12-25 with two real games on two machines (one drawing about 11 frames a second):
same start, news 5 to 12 ticks old, same winner on both.
Development options: `--lan-host N` (start with N players), `--lan-join ADDRESS`, `--lan-name NAME`. `tools/lan_peer.c` is a stand-in
player for trying it with one running game (`make lan-peer`).
Fallback body paint travels as three bytes. Complete visual configurations use the local assembled geometry and paint/vinyl atlas,
including the paint finish; incomplete or invalid configurations keep the plain model/RGB path. See “Car appearance” below.
Each pose also carries normalized idle-to-maximum revs and engine load (one byte each), bottle-open and player-one drifting flags,
the result of the existing purge rule, plus a 32-bit exhaust event counter and its latest strength. The counter and strength persist in later poses: loss of the event's packet
still gives one burst, and repeated or older packets give none. [port choice] Several unseen events coalesce into the latest burst;
there is no history of earlier strengths. Counters wrap modulo 2^32, with forward gaps smaller than half the range.
Strength must be finite and in 0..1 (the existing maximum turbo level 3 plus the half-level bonus); unknown pose flags are refused.
The fitted purge-part key also travels, so the existing resource reader selects that car's authored emitters; a missing part gives no purge.
A complete six-player snapshot is 719 bytes, including the roster generation and event kind, within the 1200-byte packet limit. Version 12 peers are required on both ends (six-person follow-up below).
The purge flag preserves the actual throttle/speed decision independently of engine load (which includes torque cuts).
Network engines use those revs and load through the opponent distance, level, cutoff and Doppler path. Each remote car has its own
exhaust/purge particles, flame counter and tyre smoke with a separate random stream, bounded to five remote cars. The existing
`car_exhaust_frame` uses cached `CarSwitchCandidate.exhaust` mounts: opponent geometry bytes have already been freed. Smoke uses
player one's existing rear-wheel positions and emission/aging rules, gated by the sent drifting flag. AI and both local players keep
their existing paths. No per-frame storage allocations are added; existing effect resources load lazily.
Open: contacts move only the own car's side.
The race goes on under the pause menu, which then holds only "Quit to LAN Main Menu" (tried).

## Through the menus (`src/fe_lan.c`, `lan_pages` in `src/fe_menu.c`)
The original: Main -> `UI_PC_LAN_ServerSelect` (server list, Host) -> `UI_PC_LAN` (name) -> `UI_OLMAIN` (Lobby, Select Car, Options)
-> `PC_OL_Lobby` -> mode, track, options -> `PC_OL_GameRoom` -> `UI_OLPreRaceStart`. This port has one host per game and no separate
server, so the first three pages are left out: the name is the profile's, the car is chosen on the way into a game. [port choice]
- **Games** (`PC_OL_Lobby.fng`, 0x4f1150; rows 0x4d1380): Name, Type, Racers, Course, Connection of every game found. Create, Join,
  Refresh; Filter opens the authored filter list (details below). Unused rows are empty and an empty row cannot be joined (0x4f1629). Left / Right choose the button,
  Up / Down a game; a tap selects a row, a second one joins.
- **Create**: mode, track, options (password protection/entry/confirmation, direction and laps, 0x4b41c0; laps 2 to 10, lap-based Drift/Street X 4 to 10, 0x4b3e40), car, room. Circuit, Sprint, Street X, Drift (lap or downhill) and URL.
  Titles 0x47b276ef, 0x766a0edf, 0x245448db (0x4e2b82, 0x4e3119, 0x4ef533).
- **Room** (`PC_OL_GameRoom.fng`, 0x4e4320; rows 0x4d1ea0): the host's Start Race stays grey until at least two are there;
  the others switch Ready / Cancel Ready and cannot leave while ready (0x4e5557). Leaving asks first (0xc304fa53 host, 0xa632eead others).
  The selected player's car and the event stand on the right.
- **Start with unready players**: all ready goes straight to loading (`0x582980`, `0x4bb6e0`). Otherwise the host starts a ten second
  countdown (`0x49f240`), sent in every room snapshot. Object `0xa6f52ee0` shows `OL_Countdown_Timer=0x9b8c9d7a`
  (“Race Countdown:  %d”) with `Flash` (`0x4e59c9–0x4e5a02`). Readiness still toggles; everyone ready ends the wait early (`0x4d290e`).
  At zero unready players are kicked; at least two survivors go to loading (`0x58a89a–0x58a9b0`). Otherwise the countdown cancels and
  the host sees `0xd616e55a` (`0x4bb88c–0x4bb8d7`). The only call to the original cancellation routine `0x58ab40` is `0x4bb8ad` in
  that failure path: no manual host cancel action was found in the room handler `0x4e4a30–0x4e5cd9`, so none is added.
  [assumed] Losing the minimum during the wait cancels immediately. New joins are refused during the wait. [port choice]
- **Kick**: accepting another player's row as host opens the authored three-button sheet with Kick Player (`0x35aaa91c`),
  Send Private Message and Cancel, initially Cancel; the message is the player's name. This is a subset of Host Options (`0x4e5386–0x4e5446`,
  `0x4d2ba0–0x4d2f67`). The sheet/name presentation is [assumed]; the original uses its own options panel. Self, empty rows and
  client selections offer no kick. Confirmation rechecks the captured player identity and lobby state, including reused slots.
  The removed player sees `0x7d162708` and returns to the games list (`0x4d2984–0x4d29bf`).
  A room refuses that source IPv4 address for 60 seconds, regardless of UDP port or identity; existing players sharing the address
  stay connected. A new room clears the bans. [port choice] The bounded 64-address table refuses new joins for 60 seconds if full.
  Lost kick packets are answered again when the removed peer next sends its state, even during loading. Kicks require the host's
  address/port, room, version, recipient identity and exact packet length; a client's kick is ignored. BYE also checks its sender.
- **After the race**: the results page offers Quit Race only (0x4e9731) and no statistics page (0x4e9acb). It leads back to the room for
  the next race; [assumed] the original's own way back was not found. Quitting a running race leads to the list of games.
- A game that is full, has started, has another version, or ends says so and leads back to the list.
- An event this copy of the game does not have, or a car name that is not a plain name, is refused.

Tried 2026-12-25 with one real game and the stand-in, in both roles: create and start, join, two races in a row from the same room, quit
in the middle of a race, back to Main. `make fe-lan-test` checks the pages' decisions without a renderer, including player rows,
kick/Cancel sheet labels, countdown object/text and kick/minimum notices. `tools/lan_test.c` also checks expiry, early completion, automatic cancellation, too few survivors,
kick and ban expiry/rejoin with a fresh socket, client-forged and malformed removals. Their full suites use loopback sockets. `make build/fe_lan_test build/scratch/lan_test` compiles both without running them;
`make fe-lan-test-no-sockets lan-test-no-sockets` runs only their in-memory checks.

## Room event settings and additional modes (static trace, 2026-12-25)

Read `speed2.nocd12.exe`, PC 1.2, with `re-tools/dis.py` (Capstone) and `re-tools/xref.py`; no original game or sockets were used.
Addresses are virtual addresses. This extends the static map in `handoffs/LAN-SCREENS.md` (outside this worktree).

- **Read in the program:** LAN Create offers Circuit (`0x4b2da7`), Sprint (`0x4b2def`), Drag (`0x4b2e34`),
  Drift (`0x4b2e79`), Street X (`0x4b2ebe`), URL (`0x4b2f03`) and Outrun (`0x4b2f34–0x4b2f63`).
  The `0x200` branch excludes Free Run (`0x4b2f8f–0x4b2fe0`). These are reachable row additions, not merely language strings.
- **Read in the program:** Create at `0x4faa22` calls `0x4ef1b0`; workflow construction `0x4e2900–0x4e2a07`
  installs Mode forward `0x4b2a80`, Track forward/back `0x498240` / `0x4982b0`, Options forward/back
  `0x498220` / `0x4b2af0`. In LAN, Options forward returns the room package pointer (`0x498220–0x49823b`).
  Direction is added only for eligible tracks (`0x4b43df–0x4b4485`); laps omit Sprint/Drag/Outrun/downhill Drift
  (`0x4b448f–0x4b4528`), with minimum 2 for Circuit/URL and 4 for lap Drift/Street X (`0x4b3e40–0x4b3f9b`).
- **Not found:** an original host row, button, sheet or callback for changing track, direction or laps while keeping the room;
  therefore its edit pages, Apply/Cancel behavior and effect on the other players' readiness are **not established**.
  Rechecked the complete room dispatcher `0x4e4a30–0x4e5cd9`, action handler `0x4d1bd0–0x4d1cda`,
  host panel `0x49faa0–0x49fd06`, host/client row builders `0x4d2ba0–0x4d33f0`, and workflow callbacks above.
  Accept on Start/Ready handles start/readiness (`0x4d1bee–0x4d1cd1`); accepting other player rows opens the host/client
  panel (`0x4e5386–0x4e5446`), whose host rows are View Track Map, View Car, Private Message and Kick.
  Accepting one's own player row is excluded there (`0x4e53a8–0x4e53be`). No event editor was identified by these paths.
  The only direct calls to workflow entry `0x4ef1b0` are `0x4ef2af`, `0x4fa47f`, `0x4faa22`, `0x4fc06f`;
  the room dispatcher does not call it. This negative static search does not prove that no other route exists.
- **Port choice / assumed interaction:** the host selects their own player row, accepts **Change Event** / Cancel on the existing
  sheet (Cancel initially), then uses `UI_QRTrackSelect.fng` → `UI_QRModeOptions.fng` → the same room. No new coordinates
  are introduced. Track Back cancels; Options Back returns to Track; Options Accept
  applies. The mode stays the room's mode; no car page or new room is involved. Editing is unavailable during the room countdown,
  loading and racing, and for every guest. The pending sheet rechecks these conditions before opening the editor.
- **Port choice / assumed readiness:** a changed track, direction or lap count clears every guest's Ready, retaining host readiness,
  names, cars, identities and membership. Unchanged Apply and Cancel preserve readiness. The host schedules the next snapshot
  immediately; guests clear their own Ready on receiving its new settings revision. Guests echo that revision with their state,
  so a delayed Ready for the previous event cannot restore readiness. Older settings snapshots are ignored; a new round also
  advances the revision. Protocol **10** is required on both ends; there is no mixed-version compatibility.
- **Built:** Street X uses the existing progress/finish rules with the network field (up to four people), no computer racers or
  traffic. Lap-based Drift uses the existing scoring/banking rules and 4..10 laps; each owner sends checked banked points
  (0..1,000,000,000). Final scores persist with finish/failure, including loss/repetition; finishers rank by points, with equal
  scores sharing a place as in `rr_points_place`. The results' existing Points column shows the whole human field.
  Live remote scores show banked points, not another machine's pending chain. No per-frame allocations were added.
- **Earlier stop (superseded by the implementation below):** downhill Drift's present rules allow zero opponents (`src/fe_track.c:148`), so its courses are filtered out of LAN.
  Drag is not enabled: its course 4402 permits only two opponents (`src/fe_track.c:149`), whereas admission still fills the fixed
  four-player room (`src/lan.c:255–267`); there is no event-specific capacity negotiation that could preserve an existing roster
  safely on that course. Its local lane adapter is at `src/main.c:12799–12810`; a complete LAN Drag path was not built or tried.
  The earlier implementation assumed URL needed a shared multi-round series/points/next-course transition; this was not traced for LAN. Local series creation is `src/main.c:12781–12791`,
  local progression `src/main.c:11407–11413`, while `LanRace` (`src/lan.h`) carries only one event and the LAN results path returns
  to the room. No series protocol was added. Both modes stay disabled; Outrun also remains unavailable.

Validation here: both complete network test binaries compiled; only `--no-sockets` was run. In-memory tests cover host edits,
retained membership, guest refusal, changed/unchanged readiness, stale Ready, old/repeated/truncated settings snapshots,
countdown edit refusal, score relay/ranges and the maximum 492-byte snapshot. No original runtime, renderer, real race,
two-machine session or socket-based test was tried for this change.

## Remaining modes follow-up (static trace, 2026-12-25)

Read the supplied PC 1.2 executable with `../re-venv/bin/python -P ../re-tools/dis.py`, `xref.py`, `str.py`;
read `UI_QRModeOptions.fng` from the installed `FRONTEND/FrontB.lzc` with `tools/fng_dump.py`.
`src/lan_play.*` and `src/lan_net.*` do not exist in this checkout: their current counterparts are
`src/lan_race.h` and `src/lan.c` / `src/lan.h`. Read those, `src/fe_lan.*`, `tools/lan_peer.c`, the quick-race
track/options builders, `ai_race_prepare`, single-player scoring/results and `DRIFT-DRIVE.md`.
The statements below supersede the earlier lap-minimum and six-player Street X claims.

### What the original offers

- Create's reachable rows are Circuit, Sprint, Drag, Drift, Street X, URL and Outrun
  (`0x4b2da7`, `0x4b2def`, `0x4b2e34`, `0x4b2e79`, `0x4b2ebe`, `0x4b2f03`, `0x4b2f5e`).
  The `0x200` LAN branch excludes Free Run (`0x4b2f8f–0x4b2fe0`). Downhill is a course subtype within Drift.
- The track list enumerates track records through `0x4cded0–0x4cdf06`, applying `0x4987c0`.
  LAN/online refuse IDs **4000 and 4801** (`0x4987ed–0x498800`), reject record byte `+0x88`, then
  select the mode's eligibility flag from record `+0x94` (`0x498808–0x498874`). There is no downhill
  `+0x80` exclusion in that predicate. A course's actual catalogue flags remain the source of its mode.
- The LAN options dispatcher is `0x4e2c70–0x4e2d64`; its common builder is `0x4b41c0`.
  All modes have password protection/entry/confirmation. Eligible reversible courses add Direction
  (`0x4b43df–0x4b4485`). Sprint, Drag, Outrun and downhill Drift force **1** lap and omit the lap row
  (`0x4b448f–0x4b4528`). Circuit and URL have **2..10** laps; lap Drift and Street X **4..10**
  (`0x4b3e72–0x4b3f48`, independently `0x498400–0x49843d`). The earlier document swapped URL/Street X here.
- Maximum Racers defaults to the upper bound: **4** normally, **6 for URL (mode ID 4)**, **3 for Drag
  course 4402 (0x1132)**. Its selector cycles from **2** to that upper bound in LAN
  (`0x4b3110–0x4b321a`; `0x4b45a2` clears `0x850098` before constructing it).
  Six was previously misattributed to Street X (original mode ID 10). These are human-room limits,
  not `fet_race_options().opponents+1`: downhill's zero computer cars cannot establish its human limit.
- LAN skips the computer-car option at `0x4b4528–0x4b4532` and clears `0x850098` at `0x4b45a2`.
  The remaining shared rows include car restrictions and collision; Race Breaker is omitted and cleared for
  Drift/Street X (`0x4b46ac–0x4b472b`). The final non-LAN row is skipped at `0x4b472b–0x4b4790`.
  Complete runtime effects of those shared restrictions/collision settings were not traced in this follow-up.
- Drift ranking reads the local banked float at points `+0x2c` or the network participant result through
  `0x5f0220`, writes rank-row `+0x10`, then sorts with `0x56cdd0`
  (`0x56ddd0–0x56dedc`). That comparator orders larger scores first; `0x56dd90–0x56ddc5` returns
  the participant's one-based list position. **Not found:** equal-score final tie policy, leave/DNF policy,
  or a complete LAN downhill human-start/ghost/collision path. Equal places in this port remain a port choice.
- Drag setup sets its selector at `0x53f6a8`; URL at `0x53fa50`. LAN reads the chosen course/laps/direction
  rather than the quick-race profile (`0x53fb05–0x53fb64`; Drift `0x53f867–0x53f8c2`).
  **Not found in this follow-up:** the final LAN Drag/URL ranking comparators, a LAN URL series transition,
  or evidence that the quick-race multi-heat selection applies in LAN. No series requirement is inferred.
- **Change Event still not found in the original.** Rechecked direct references to workflow entry `0x4ef1b0`:
  `0x4ef2af`, `0x4fa47f`, `0x4faa22`, `0x4fc06f`. None establishes a room edit callback; the host panel
  `0x49faa0–0x49fd06` does not identify one either. The existing port interaction remains explicitly assumed.
  The FNG dump establishes the shared reusable option rows, not their mode reachability. Icon literals
  `0x78f88c/0x78f8a4/0x78f8b8` resolve to Short Track / Drift / Drag with `str.py`; icons alone prove no mode.

### Earlier stop at Downhill Drift (superseded below)

The requested first mode needs a human field arrangement that single player does not supply.
`ai_race_prepare` (`src/ai.c`) explicitly rejects positive opponents on downhill, then binds a **solo**
player course and returns zero. Its borrowed driver is for the solo route checker. `ng_field` instead
requires one prepared opponent slot per remote human; the race collectors/results iterate those slots.
Merely unfiltering downhill produces no remote field and cannot collect a complete race. The original's
`0x53f8ae–0x53f8c2` clears **computer cars** on downhill, not the LAN room's human count.
`DRIFT-DRIVE.md` supplies the existing driving adapter for both subtypes; it supplies no missing field setup.
No shared solo start, manufactured grid offsets, ghost policy or new scoring rules are assumed here.
Following the requested stop rule, **Downhill Drift is not enabled; URL and Drag are not implemented next**.
Single player does have URL series helpers (`rr_url_*`, `m7_url_events` / `m7_next_url`) and Drag's lane,
manual-shift and failure rules, but their existence does not resolve the first mode's field dependency.

`src/lan_event.h` now centralizes the supported-course/settings check. The list refuses Join for an
unsupported or invalid event; the room refuses Ready/Start; the loading gate uses the same check.
The development network adapter also refuses unsupported local race kinds/subtypes before preparing a field.
Track selection uses the same supported-mode predicate and the original's two excluded IDs. Displayed
room capacity uses the traced human limit (capped by the four-player transport), not computer-car limits. Street X's
network lap minimum is corrected to 4, including opening options after a 2-lap Circuit selection.
The transport remains catalogue-independent: it can carry a refused event, but does not authorize loading it.
Protocol stays **10**: no message or wire field changed. No per-frame allocations or retail tables added.

`tools/fe_lan_test.c` adds in-memory settings round-trip and Join/Ready/Start refusal checks separately for
downhill Drift, URL and Drag, plus lap/direction/computer-car/traffic bounds and leaving a refused room.
It also adds a **socket-only** loopback test for each refused mode (discovery, injected low-level join,
room refusal and guest departure). These are refusal tests, not evidence that any new mode starts or
produces results. No result-order test for a new mode is claimed; implementation stopped before one exists.
Socket-free LAN and front-end suites pass with installed assets. The required
`. ../env.sh; ../re-tools/fastbuild.sh "$PWD"` returned **rc=0**; the main-source rebuild reported three
pre-existing path-formatting warnings and the final incremental build reported none. `fe-track-test`,
`race-options-test` (including field/direction checks) and `git diff --check` also pass. The socket test binaries compile;
their socket paths were not run. No game, renderer, original runtime, real race, branch change or commit was tried.

## Password, Filter and chat (static trace and implementation, 2026-12-25)

Read the user's PC 1.2 `speed2.nocd12.exe` with `../re-tools/dis.py`, `xref.py`, `str.py` and the installed
`FRONTEND/FrontB.lzc` / `LANGUAGES/English.bin` with `tools/fng_dump.py` / `lang_key_audit.py`.
The trace used the existing `../re-venv` interpreter (`python -c` to avoid `dis.py` shadowing the standard library).
No original process or sockets were opened. Addresses below are virtual addresses. All three features have **LAN** paths;
none of these controls is merely an online-only language string.

### Read in the program

- **Password creation:** LAN's shared `UI_QRModeOptions.fng` builder `0x4b41c0–0x4b430c` constructs Password protected?
  (`0x744a80a7`), Enter password (`0x9953843b`) and Confirm password (`0x97cb518b`) before event options.
  The switch uses Yes/No, `0x4b34f0–0x4b3544`; the entry and confirmation display stars when set,
  `0x4b3550–0x4b35e2` (fixed seven-star literal at `0x7912a8`; empty-field key `0xbb298a80`). Both input constructors pass limit 12 and input mode 5 (`0x4b426d–0x4b4296`,
  `0x4b42d6–0x4b4304`). The shared private-room flag can disable protection (`0x4b34f0–0x4b3515`).
  Accept checks length **3..12** (`0x4ef6e7–0x4ef738`), displaying length key `0xd29a1a18` with bounds 3 and 12;
  then checks equality and displays `0xff99d845` (“Entered passwords do not match.”), `0x4ef738–0x4ef77f`.
- **Password join:** Join Game in `PC_OL_Lobby.fng` opens `UI_OLPassword.fng` for protected sessions (`0x4f1732`).
  Its constructor `0x4d1810–0x4d190b` binds PASSWORD (`0xb34ab032`), ENTER_PASSWORD (`0x332c0b6f`), limit 12,
  input mode 5. Display `0x4bb450–0x4bb4d4` substitutes stars. Back closes the package and notifies the list
  (`0x4bb51a–0x4bb53f`); Accept closes it and retries Join (`0x4bb548–0x4bb591`). Wrong password shows
  `0xb5eaa702` (“Incorrect password entered.”); full uses `0xd155595a`, started uses `0x1c098ddf`, in
  join callback `0x49ebbc–0x49ec40`. The list's Lock_Icon objects are updated at `0x4bafd0–0x4bb09b`.
- **Filter:** button Filter (`0x3a36f0a8`) in `PC_OL_Lobby.fng`, dispatch `0x4fceec–0x4fcf30`, opens
  `UI_OLFilters.fng`. Constructor `0x4d4560–0x4d4799` adds Game Mode (`0xfd81b9f7`), Car Performance
  Restrictions (`0x96a1e80f`), Race Breaker (`0xb82a976e`), Collision Detection (`0x7712e575`). Ranked is skipped
  for mode `0x200` (`0x4d465b–0x4d466d`). Game Mode cycles Circuit, Sprint, Drag, Drift, Street X, URL, Outrun:
  the seven IDs are 0,1,2,3,10,4,8 (`0x4a0b80–0x4a0c08`); **no Any row** is in that cycle.
  Captions are selected at `0x4bcd20–0x4bcd82`. Car restrictions toggle Evenly Matched / None:
  the byte `0x85008c` is 0 for Evenly Matched (`0xfabfc6dc`) and set for None (`0xfac4999e`), the reverse of this port's field (`0x4b3300–0x4b3382`); Collision and Race Breaker toggle Yes/No (`0x4b3270–0x4b32f2`, `0x4b3390–0x4b3402`).
  Race Breaker is disabled and cleared for Drift/Street X (IDs 3/10; the additional ID 5 is outside the seven-mode cycle, `0x4a0cb7–0x4a0d43`); Apply also clears it
  for those modes (`0x4a0c6d–0x4a0c88`). Apply Filter (`0xb18a5de4`) marks the query dirty and returns to the
  list; Back returns without marking it dirty (`0x4a0c6d–0x4a0cad`). LAN refresh copies all four fields into
  the search request (`0x4bb122–0x4bb1ce` → `0x5904c0`): they constrain the returned sessions, rather than sort them.
  Request construction encodes the mode and attribute comparisons (`0x590567–0x59062c`).
- **Room chat:** `PC_OL_GameRoom.fng` has input object `0x759898cb`, Chat (`0x53f9fd5c`), restored Chat Here hint
  (`0x7d485221`). Input path `0x4e585a–0x4e58a9` requests **160** characters. Send path
  `0x4e5c22–0x4e5ca3` calls `0x58a4e0`, with null recipient for room chat and the selected player's name for
  private chat. A shared time gate precedes entry (`0x4e585a–0x4e5880`, also `0x4e4e74–0x4e4e9a`).
  Host/Client Options include Send Private Message (`0x69b36b15`) in LAN (`0x4d2ba0–0x4d33f0`);
  its room path uses the same 160-character input (`0x4e4e74–0x4e4edb`). Self selection is excluded.
- **Chat destination/presentation:** `0x58a4e0–0x58a596` builds the message with PRIV = the supplied name, or ATTR =
  `0x80` when there is no recipient, and submits it to the shared network service. This establishes the named
  recipient versus room-chat request. Both incoming kinds reach the same room callback registered at
  `0x4e481e–0x4e4833` (`0x582860` stores callback `0x4bc110`). Receiver `0x590e95–0x590fcf` distinguishes
  `chat` and `priv`; private text adds `0xda2b33af` (“[Private message]”), and outgoing private echo uses `->`.
  Format literals are at `0x7a1764`, `0x7a1770`, `0x7a177c`; public lines use the sender and `>`.
  The callback appends to object `0x4162454c`, below the player list: `0x4bc110` → `0x4bc0c0`.
  Constructor `0x4d2a70–0x4d2b07` sets **four rendered lines**; `0x4bc010–0x4bc0b9` selects the visible four.
  Text wraps using the authored font width (`0x49f970–0x49f9ef`); the history buffer is bounded at 4096 bytes
  (`0x4bc0d0–0x4bc103`). Arrow, page/scroll input is at `0x4e578a–0x4e57f5`.

### Not found / assumptions

- The **complete original allowed-character sets** for password mode 5 and chat entry were not established.
  Checked their constructors, shared text-widget constructor `0x51e9e0–0x51ea84` and entry dispatch
  `0x55e120–0x55e15c`; a constructor mode value alone is not a character whitelist. Exact original
  rate interval, transport acknowledgments/retry behavior, and server-side recipient membership/echo rules
  were not established. Static callbacks establish the UI and named/private request, not observed delivery.
- Original filter defaults and whether Back leaves edited globals affecting a later Refresh were not fully
  established. Apply definitely requests a new query; exact backend handling of every predicate was not run.
- **Port choices:** input is printable ASCII 32..126, case-sensitive passwords, no trimming. Password limits and
  confirmation follow the traced rules. The existing profile `UI_VirtualKeyboard.fng` editor is reused for
  password and chat on keyboard, pad and touch; no profile operation runs. Password display is masked.
  This is a shared-entry adaptation, not a reconstruction of `UI_OLPassword.fng`'s PC-only widget.
  Invalid host length uses the traced length notice with its bounds substituted as data; mismatches use the mismatch notice.
- **Port Filter:** the list initially shows all discovered rooms; opening Filter defaults to Circuit / None /
  No / Yes. Apply performs a stable AND selection of mode and attributes; Back discards pending edits.
  Lock/full/latency are not filter predicates. This port advertises None restrictions, No Race Breaker and
  Yes collision, its current fixed rules. Choosing other values therefore produces an empty list; it does
  not enable unsupported race settings. Unknown event IDs do not satisfy a mode filter.
- **Port chat:** lobby only, public to current room members including sender; private to sender and selected
  recipient only (host relays it but does not display other people's private messages). Host options use the
  authored three-button sheet: Kick Player / Send Private Message / Cancel, Cancel initially. Client accepts
  another player's row to enter private text. Public Chat follows the last player in focus navigation and
  uses the authored input as its touch target. Left/Right there scroll history; touch uses the authored arrows.
  The latest four rendered lines use the authored font/width; history retains 32 messages. Frontend markup
  bytes `^`, `$`, `~` display as `?` so received strings cannot inject UI commands/glyph tokens.
  These entry/selection/scroll adaptations and 32-message history are port choices.

### Built protocol and validation

Protocol **10** is required on both ends. Discovery advertises a locked bit and fixed filter attributes, never
credentials. `MSG_JOIN` alone carries a bounded password; the host checks it before admission, without logging
it. State packets remain separate. A four-car posed `MSG_ALL`, including its four-byte roster generation, is
**492 bytes**; chat requests/deliveries are 184/197 bytes and acknowledgments 19 bytes.

Chat uses independent stop-and-wait sequences in each direction and per-recipient FIFO queues (16 lines each).
A client has one pending line. New lines are limited to two per second locally and by the host; duplicates
are acknowledged without displaying again. Clients retry every 200 ms; host delivery repeats at the lobby
state cadence until acknowledged. A broadcast is admitted atomically to all current recipient queues or
backpressured. Private selection and queued requests capture the roster generation: a reused slot cannot
receive a previous occupant's message. Departure/kick clears that recipient's queue; only current membership,
identity and source endpoint authorize incoming chat. Every new text field requires terminated, zero-padded,
printable bounded data and exact packet length. Received text is never a format string or filename.
All queues, history and rendering scratch space are bounded; no per-frame heap allocation is added.

`lan_test --no-sockets` exercises wrong/right and maximum-length passwords, locked/full discovery and full
refusal, password secrecy in discovery, truncation/trailing/control bytes, chat order/retries/duplicates,
rate limits/backpressure, 160/161-character boundaries, private routing/stale roster refusal and a kicked
source. `fe_lan_test --no-sockets` checks password rows/validation, filter criteria and Apply/Back, and room
controls; with installed data it binds Filter/room packages and checks four-line chat, markup literalization,
authored lock/unlock scripts, actual filtered discovery results, touch hit paths, physical keyboard and pad entry. Full socket suites are compiled but left to the user.
Final validation: `. ../env.sh; ../re-tools/fastbuild.sh "$PWD"` returned **0**, no warnings;
both complete test binaries compiled and their `--no-sockets` runs passed with installed data. The protocol
suite also passed UndefinedBehaviorSanitizer. AddressSanitizer could not initialize its reserved address range
in this environment; the debugger's process-tracing approval was unavailable, so those checks are not claimed.
No original runtime, actual renderer, touch device, live peer or two-machine delivery was tried here.

## Car appearance (static trace and implementation, 2026-12-25)

Read PC 1.2 `speed2.nocd12.exe` with `../re-tools/dis.py`, `xref.py`, `str.py` and the existing interpreter,
following `../handoffs/LAN-SCREENS.md`. Addresses are virtual. No original process or sockets were opened.

### Read in the program

- **Custom cars are supported by the LAN selection/transport path.** Mode `0x200` enters the shared car-filter
  cycle at `0x4eee20–0x4eee35`; it can select categories 1, 2, 4 and `0x10`, subject to availability
  (`0x4eee41–0x4eef09`), rather than forcing stock category 1. LAN Accept uses `0x498000`
  (`0x4fc42d–0x4fc437`), then retains the selected database key (`0x4fc4db–0x4fc506`).
  The transport below serializes installed parts without a stock-only condition. This establishes that customized
  configurations can travel; it does not establish eligibility of every career/bonus car under every room restriction.
- **The room property:** `0x587630` allocates a `0x204`-byte buffer, calls `0x5f0320` with its third argument 1
  (`0x587671–0x5876a1`), encodes the resulting bitstream through `0x576130`, prefixes it using `%02X%03X`
  (`0x5876ff–0x58770c`, literal `0x7a1408`) and stores property **C** with capacity `0x200`
  (`0x587762–0x587778`, literal `0x7a1314`). This is the original's property representation, not this port's packets.
- **Parts, paints and vinyls:** `0x5f043d–0x5f04be` writes count **170** and loops over all installed part slots.
  Getter `0x6102f0–0x6102fb` reads vehicle `+0x590 + 4*slot`; `0x61b520` converts each present part record to its
  position in the loaded record lists. Missing entries use `0x3e80`. The receiver resolves IDs with `0x61b630`
  and installs them through `0x631d20` (`0x5f0643–0x5f069a`); these are list indices, not filenames or stable hashes.
  Paint and vinyl selections therefore use installed part slots in the same list, rather than uploaded colour images.
  Their complete slot-by-slot LAN attribute mapping was **not independently decoded here**. The common visual-slot
  consumers are documented in `VINYLS.md`, `PRESET-CARS.md` and `CAREER-SHOWROOM-PARTS.md`.
- **Performance and tuning also travel in the original:** the serializer writes the quantized model ID and a 32-bit
  value obtained through `0x5b5350` / `0x59a520` (`0x5f033d–0x5f037b`); the meaning of that additional value was
  **not established here**. It writes ten presence bits (`0x5f0380–0x5f03b3`), nine packed upgrade bytes from
  `0x5994f0` (`0x5f03b5–0x5f03f9`), then the **41 selected tune bytes** at vehicle `+0x398`
  (`0x5f03fb–0x5f0406`). The inverse copies those bytes and rebuilds the vehicle (`0x5f05b7–0x5f05e9`).
  See `TUNING-PHYSICS.md`, “A separate record serialization path”, for the tune and part-list trace.
- **When:** selected-car construction feeds C before the auxiliary-property send, including
  `0x4e3886–0x4e38cb` (selected profile car through `0x515d00`) and `0x4e41bb–0x4e4281`
  (record's virtual constructor). Other direct pairs are `0x4e2201/0x4e2211`, `0x4e2ee7/0x4e2ef7`,
  `0x4e8354/0x4e8364`. Send routine `0x58e080–0x58e207` adds eight performance-summary bits under **R**
  and submits **TEXT** via `0x5869a0`. Property C is checked for its prefix/length and decoded at
  `0x5854c0–0x585622` into `0x5f04d0`. Participant loading also uses the full serializer with argument 1
  at `0x5fe570–0x5fe5c7`, after `0x5ed920` finds the participant record.
- **Not found:** the complete LAN-specific scheduling/retry policy beneath that property service, a packet capture,
  every edit notification that refreshes C, and proof that every listed caller executes in LAN. No frequency,
  original 512-byte UDP limit or exact original wire format is inferred from the property-buffer capacities.

### Built here (port choices)

- Protocol **10** is required at both ends. Visual schema 1 is **40 little-endian numeric words / 160 bytes**:
  car key, kit and independent geometry choices, widebody/carbon, rim brand key/style, packed RGB override, four paint part keys
  (body/rims/calipers/muffler) and four vinyl layers (part key plus three colour part keys).
  Legacy geometry selectors with no effect on assembly are canonicalized by the sender. The packed RGB retains the sender’s
  displayed body colour (including its existing colour override); paint part keys still choose the finish. No performance package,
  tune, path, filename, format string, geometry or texture pixels are in this document.
- `MSG_VISUAL` / `MSG_VISUAL_ACK` carry room, recipient secret, roster generation, owner slot, revision,
  checksum, exact total length and fragment number. Two fixed fragments carry 96 and 64 payload bytes;
  whole packets are **126 and 94 bytes**, ACKs 30 bytes. Missing ACKs retry every **200 ms**. A receiver
  acknowledges individual fragments only after the whole checksum/shape is verified; duplicate fragments then
  elicit the corresponding ACK again. FNV-1a is an accidental-corruption checksum, not authentication.
- The host authenticates the source slot and relays complete documents independently to each recipient. Each
  full state advertises the owner's visual revision: an announced edit makes the old document unusable immediately,
  including an edit whose replacement never completes. Roster changes clear delivery ACKs; clients discard remote
  assemblies, removed slots are cleared, and stale roster packets cannot populate a reused slot. A late new member
  receives existing configurations. Unchanged configurations produce no new revision or transfer after ACKs.
- The fallback RGB uses one byte/channel, leaving room for a 32-bit visual revision per player while reducing the
  maximum four-car pose snapshot from 512 to **492 bytes**. Locally supplied floats are still checked before encoding.
- `ng_field` freezes complete configurations when loading starts. `lan_car.h` resolves model names through the
  receiver's `GameCatalog`, kit/part choices through its geometry/library catalog, rims through its wheel catalog,
  paints through their actual part/group and vinyl part keys through GLOBALB plus that car's actual artwork/mask slots.
  The rim loader uses the existing hub fit derived from geometry. A missing, incomplete, mismatched, invalid or failed
  appearance falls back to the existing plain model/RGB loader; it never gates readiness or race start. The next room
  can send a new configuration. Receiving/retrying performs no file loads; assembly and uploads happen at race load.
- The existing opponent **128 texture-map entries** and **2048 available texture keys** remain unchanged; an aftermarket
  rim consumes one of those 128 entries. Four vinyl layers are baked into **one** replacement RGBA8 paint atlas,
  not retained as four GPU textures. Stock-car textures still use the existing upload/override paths and shared override
  budget. Source archives, masks and decompression buffers are local, temporary load-time data; no per-frame allocations were added.
- **Reproducible memory example, not a universal bound:** `lan_visual_assets_test` loads DDAY_PLAYER_CAR from the installed
  data (350Z, KITW02, Racing Hart style 7, ART_F_6). At 512×512 the replacement paint atlas costs **1,048,576 bytes/car**,
  so four dressed cars need **4 MiB** of atlases. It counts requested texture storage, including mip chains and the rim,
  for four independent copies: **10,719,296 bytes** native compressed or **12,128,248 bytes** with RGB(A) mip chains,
  each including the 4 MiB of atlases (14 body texture keys plus one rim per car). This excludes geometry,
  shadows, environment targets, driver padding, HD overrides and temporary decode buffers, so it is not process RSS.
  Different installed cars/overrides have different costs; the retained 128-entry limit is not a byte budget.

Validation: full `lan_test` and `fe_lan_test` binaries compiled; only `--no-sockets` ran. Visual checks cover split delivery,
loss/retry timing, duplicate ACKs/data, reversed order, truncation/overlong data and declared size, damaged checksum,
local range/catalog/group checks, an announced in-room edit, host relay/round trip, leaving halfway and starting with
an incomplete appearance. The installed-file asset test checks actual kit/part/rim/paint/vinyl availability and prints texture accounting. `DRESSED=DDAY_PLAYER_CAR`
with `OPENUG2_DATA` makes `tools/lan_peer.c` send that preset (and selects its model); `lan_peer --no-sockets` validates
that local preset without creating a session. The protocol suite also passed UndefinedBehaviorSanitizer.
Final `. ../env.sh; ../re-tools/fastbuild.sh "$PWD"` returned **0**. A main-source rebuild reported three path-truncation
warnings in the existing track-path construction; the final incremental check reported none. The renderer, live delivery,
two-machine race and socket suites were not tried.

## URL, then Downhill Drift (2026-12-25)

This implementation supersedes the earlier refusals and stop above; the static menu/options follow-up remains valid.
URL was built and its socket-free frontend/field checks passed before enabling Downhill Drift.

- **URL [port choice, lead decision]:** one race on the chosen course, 2..10 laps, up to four humans,
  no computer cars or traffic. No LAN series was found. The network options include the lap row;
  admission checks the selected course, direction and laps. Preparation explicitly clears local URL series
  state. The existing network finish-tick collector and Circuit-style whole-field results table decide
  places, including the player-number tiebreak for equal ticks. Quit Race returns to the room after
  everyone finishes; leaving a running race returns to the games list. Single-player URL series stay unchanged.
- **Original start data, read only:** every catalogued downhill course in the installed data has eight
  distinct numbered `ForwardStartingPosition` records in `ROUTES*/TrackPosMarkersAll.bin`, leaf
  `0x34146`. Lap Drift and Sprint use the same record shape. These are real XYZ/heading records,
  not extra positions manufactured around a solo start. No asset bytes or coordinate tables were added.
- **Original code trace (PC 1.2):** LAN-aware participant ordering `0x5f92c0–0x5f9456` walks the
  configuration records at `0x89e810` in `0x940` strides, matches participant ID at `+1`, and writes
  one-based starting order at `+3` (`0x5f9435–0x5f9437`); LAN `0x200` is explicitly tested in this routine.
  The common vehicle setup calls `0x6065b0` at `0x60a774`. It requests six poses from `0x5eb5d0`
  (`0x6065bf–0x6065cb`), then matches participant order `+3` and passes each pose to vehicle construction
  `0x606480` (`0x6065e0–0x6066ab`). A saved/custom pose flag at `+0x91c` can override it;
  that override's complete LAN scheduling is not established here.
  `0x5eb5d0` hashes the Forward/BackwardStartingPosition name, counts/reads matching markers with
  `0x5d8560` / `0x5d8620`, matches marker slot `+0xc`, and copies XYZ `+0x10..+0x18` and heading
  `+0x20` (`0x5eb5f0–0x5eb665`, `0x5eb6fd–0x5eb71c`). It then queries ground height
  (`0x5eb7d0–0x5eb7f4`). No Drift/downhill/Sprint distinction appears in that placement path.
  Its insufficient-marker fallback can generate a formation; this port does not use it.
  Downhill's separate one-lap/zero-computer setting remains `0x53f8ae–0x53f8c2`, not a human capacity.
- **Downhill built:** `AiTrafficWorld.race_humans` opts the network adapter into a complete human field.
  `ai_race_prepare` uses the existing named-grid search with the course's exact marker XY and heading,
  road/ground, body clearance, overlap and four-wheel support checks. Every remote has its own prepared
  slot; insufficient markers or incomplete preparation reject the start. No offsets or per-frame allocations
  are added. Solo preparation retains its zero-opponent branch. Network downhill has one lap, no lap row,
  no traffic/computer cars, banked-point ranking and equal-score shared places, exactly as network lap Drift.
  The original's final tie/DNF/leave and full ghost/collision policies remain unestablished; the existing port
  policies and local-owner contacts remain port choices. The room editor now counts downhill entries too.

Validation: `. ../env.sh; ../re-tools/fastbuild.sh "$PWD"` returned **0**, with three pre-existing main-source
track-path truncation warnings. `make fe-lan-test-no-sockets lan-test-no-sockets lan-race-test race-options-test`
passed. Existing `race-ai-test`, `race-series-rules-test` and `race-drift-rules-test` also passed, including
the solo downhill preparation/drive and local URL progression checks. Frontend checks cover track lists,
lap options/bounds, admission, ready/start, settings round trips and
leaving. The synthetic field test checks all four owners, exact source slots, road support, distinct nonoverlapping
cars, lap propagation, insufficient downhill markers and unchanged solo behavior. `lan_race_test` exercises the
actual `ng_field` / `ng_settle` / `ng_score_place` helpers and results comparators: time order, equal ticks,
score order/ties, DNF and quit. `make lan-field-assets-test` builds a read-only, socket-free installed-data check;
`build/scratch/lan_field_assets_test "$OPENUG2_DATA"` passed **17 courses (six downhill, eleven URL)**, each
with three prepared remote cars at distinct authored positions on road with four-wheel contact and no overlap.
This uses neutral car dimensions; every fitted car body has not been tested.

Socket tests were written and compiled, **not run**: `tools/fe_lan_test.c` covers both modes through discovery,
join, loading, race, finish, results, room and leave; `tools/lan_test.c` covers four people, URL then downhill in
the retained room, relayed scores/finish ticks and leaving. Run `make fe-lan-test lan-test` separately.
`lan_peer CAR SECONDS FINISH_TICK EVENT LAPS` can host either mode (LAPS=1 for downhill, 2..10 for URL),
or omit EVENT to join either; `SCORE` still supplies banked Drift points. It follows the other car for observation,
not autonomous course driving. No game executable, renderer, live race, socket suite or two-machine session was run.

## Finding games
A broadcast every second. iOS allows an application to broadcast only with a special permission from Apple, so every three seconds the
search also asks the addresses 1 to 254 of this machine's own private networks (`lan_ask_local`); iOS shows its usual question about the
local network once. Scripted runs do neither beyond the broadcast. Not tried on an iPad or iPhone yet.

## Open
1. Two real games through the menus on two machines; an iPad.
2. Outrun. URL now supports the original six-player capacity (0x4b3110).
   Original room event-edit controls and readiness semantics remain untraced; the port flow above is a port choice.
3. Traffic and computer opponents: none, as in the original's options.
4. The room's Challenge row (the cars' ratings compared, 0x4bbd6c) is hidden; the player's statistics icons stay as authored.
   Ranking Class is N/A and the connection lights are always the best state on a local network, as in the original (0x4bbf33, 0x4bbf56).
5. The items at the end of "In the race".

## Drag in rooms (2026-12-25)

This supersedes the earlier Drag refusal. Lead decisions: one race, one lap on the chosen course;
four people, except three on 4402; no computer cars or traffic. Single-player Drag is unchanged.
Only the missing participant/grid and remote-failure paths were followed in PC 1.2
`speed2.nocd12.exe`, read statically with the existing disassembler/interpreter. No original process ran.

### Additional trace

- **Participant to numbered lane:** `0x5f93ab–0x5f93d0` matches the participant ID against configuration
  records (`0x89e810`, stride `0x940`, ID at `+1`). The shuffled session order becomes one-based
  configuration `+3` at `0x5f9435–0x5f9437`. The LAN tests are at `0x5f93e7–0x5f9401`.
  The common vehicle builder matches that order to its pose number (`0x6065e0–0x606613`) and passes
  that pose to `0x606480` (`0x60669a–0x6066ab`). `0x5eb640–0x5eb659` matches the zero-based
  marker number at `+0xc`; `0x5eb6fd–0x5eb71c` copies XYZ and heading. Thus a participant's grid
  number selects authored start data, rather than a lateral offset manufactured from another car.
  The existing custom-pose override and insufficient-marker fallback described above remain separate.
  Compact player-number order in this port is a deterministic port choice, not the original session shuffle.
- **Failures are distinct terminal participant states:** `0x607a06–0x607a76` tests car `+0x964`
  and requests state **9** (totalled). `0x607a7e–0x607b10` tests the engine via `0x5942c0`
  and requests state **8** (blown engine). Both enter the shared completion function `0x606cb0`,
  which stores the status word at race record `+0x10` (`0x606d4d–0x606d5c`).
- **What another machine receives:** `0x606e79–0x606e8e` passes participant, place and terminal
  status to `0x602000`; `0x6020d1–0x6020de` calls `0x601960`. Its serializer writes participant,
  place, a flag and the status byte (`0x601974–0x6019ce`) before the other race data. Sending goes
  through `0x58c2b0` (`0x601a27–0x601a35`); its LAN branch reaches `0x589a30`, message type 7
  (`0x589a5b–0x589aaa`). The receiving path reads the fields at `0x608dcd–0x608e22`, resolves
  the participant (`0x608f0f–0x608f26`) and calls the same completion routine with the received
  status (`0x608f6f–0x608f7d`). A remote failure is therefore an explicit engine/totalled result,
  not a locally inferred finish or disappearance. The shared path also clears car `+0x3c` object's
  byte `+0x190` for statuses 8/9 (`0x606f17–0x606f38`); that byte's complete visual/contact
  meaning was not established. No claim is made about original smoke, wreck deformation, ghosting,
  a particular opponent banner, or their scheduling from this trace alone.

### Implementation and choices

- Drag appears in mode/course selection, discovery and the existing Drag filter. Options have no lap row;
  admission requires one lap. Network launch requests explicitly contain zero computer cars and traffic;
  preparation replaces the opponent slots with the actual human field. Manual shifting, lane changes,
  heat, wall/vehicle failure thresholds and the owner-side failure drive/pose remain the single-player paths.
- Admission and discovery use the chosen course's capacity, including a vacant low player slot in a
  three-person 4402 room. A further join receives `LAN_WHY_FULL`, using the existing full-game
  notice **0xd155595a**. Change Event refuses a course too small for the current roster atomically:
  old settings, revision and readiness remain. The existing large, single-OK refusal sheet says
  “This course has fewer places than players in the room.” **No original text key was traced**
  for this event-edit refusal; it uses key 0 and literal fallback text. The room edit flow remains a port choice.
- Network Drag binds compact grid numbers to the exact first numbered source slots; no formation search,
  skipped unsupported lane or generated offset is allowed. Existing ground, body, overlap and four-wheel
  support checks still gate preparation. Named markers must be sufficient and usable. All installed Drag
  courses have contiguous first human slots. A read-only audit found 25 Drag event/direction marker groups
  across the 13 courses; their human start headings are equal within each group. No retail coordinate/lane
  tables were added to the tree.
- Protocol **11** is required at both ends. Player-state bit 6 still means failure; bit 7 distinguishes
  crash from engine failure. A crash bit without the failure bit is rejected. Packet lengths stay unchanged:
  a complete four-car posed snapshot is **492 bytes**. `lan_failure` and `ng_send` preserve the owner's
  reason; whole-state retries and host relay carry it to everyone. The first terminal outcome/reason is
  latched through repeated, older and contradictory later packets; the next room round clears it.
- Remote cars retain the owner's transmitted pose and normal appearance/sound path; failure does not
  remove their model. Their race progress records receive the failure reason and stop holding up results.
  Finishers sort by finish tick (player number breaks equal ticks), then failures as DNF, then quitters,
  using the existing network whole-field results. Failure-to-failure ordering and the existing local-owner
  contacts remain port choices. Leaving/results/room reuse follow the existing LAN paths.
- `lan_peer` reads installed Forward/BackwardStartingPosition markers once at loading through
  `tools/lan_peer_grid.h`. Its longitudinal/lateral displacement is derived from its and the reference
  participant's actual numbered starts, then rotated with the reference car. It refuses missing markers.
  `OPENUG2_DATA` is required. `FAIL_TICK=120 FAIL_KIND=engine` or `FAIL_KIND=crash` requests failure;
  the stand-in then holds its failure pose with zero velocity/engine load (a test-tool choice), repeatedly
  transmitting the latched reason. This is observation tooling, not an autonomous course driver.

Validation details and remaining runtime checks follow the final check below. Socket suites in
`tools/lan_test.c` and `tools/fe_lan_test.c` were extended for Drag discovery, admission, start,
finish/failure, results, retained-room reuse and leaving; they are compiled and left to the owner to run.

Final checks: `. ../env.sh; ../re-tools/fastbuild.sh "$PWD"` returned **0**; the final incremental
check had no warnings. The source rebuild reported the three existing `src/main.c` track-path truncation warnings. `lan_test --no-sockets` (also under UndefinedBehaviorSanitizer),
`fe_lan_test --no-sockets`, `lan_race_test`, `race-drag-rules-test`, `race-options-test` and `race-ai-test`
passed. The options target also ran its direction, field and catch-up checks. The final installed-data
field test passed **40 course/direction cases**: the previous six downhill and eleven URL courses,
all **13 Drag courses**, and all **10 selectable backward Drag directions**. Drag checks every owner
with two through the course's maximum people, exact numbered XY/heading, road/four-wheel support,
non-overlap, short/invalid-lane refusal and the stand-in's marker-derived displacement. The stand-in's
installed dressed-preset `--no-sockets` check also passed. No added test build warnings remained.
These field checks use neutral body dimensions; every fitted car body has not been tested.
Socket suites were compiled but **not run** (`make lan-test fe-lan-test` is left to the owner).
No game executable, original runtime, renderer, live stand-in session, manual shifting on a device,
or two-machine race was run. No commits or branch changes were made.


## Six-person URL rooms (2026-12-25)

This supersedes historical four-person transport limits and protocol numbers above. The wire is now
version **12**, with six player slots in every snapshot and one event-kind byte in each race.
`lan_capacity(event, kind)` returns six for URL, three for 4402 and four otherwise; unknown kind
retains four. The host sets kind from its catalogue when creating/editing a room (including development
hosts and the stand-in). Admission, discovery's open flag, room/list denominators and event-edit
refusal use those wire settings, never a receiver's catalogue. A known conflicting kind is refused by
the race adapter. Missing courses still prevent joining/loading, while the list retains the room's
own capacity. Refused edits preserve settings, revision and readiness and use the existing literal
large-dialog notice. No new dialog text or coordinates were invented.

### Room and field trace

Read PC 1.2 `speed2.nocd12.exe` statically with `objdump -D -b binary -m i386`, image base 0x400000.
Constructor `0x4e4500–0x4e4530` initializes numbered status objects **1 through 6**. The room row
builder takes the session's occupied count (`0x4d1edb–0x4d1ee8`), appends each player's named row
(`0x4d213f–0x4d24ae`), appends OPEN SLOT rows up to capacity (`0x4d24b4–0x4d25c2`), then adds
blank/disabled rows through six (`0x4d25c8–0x4d2693`). Thus all six authored player positions are
used in a full URL room; no four-row page/scroll conversion is required. The installed package test
binds all six name/status/ready objects and verifies all six names after its authored entrance animation.
The existing chat viewport still shows four messages; this is unrelated to participant capacity.

For five/six-person network URL fields, as for Drag, compact participant grid numbers bind to the
first numbered source markers. The formation-shape search is bypassed, while road, body, overlap,
course-entry and four-wheel support checks remain. No generated offsets or retail tables are stored.
The earlier four-or-fewer URL path and every single-player path keep their existing grid search.
Installed-data checks pass all **11 URL courses**, each with six people and every owner position,
plus the existing downhill/Drag checks: **40 course/direction cases, zero failures**.
As before, these tests use neutral body dimensions; all fitted car shapes have not been tested.

### Bounds and memory

- Largest datagram: **719 bytes**, MSG_ALL with six posed cars: 10 header + 10 recipient/state/time +
  17 race + 6 × (48 player + 65 pose) + 4 roster. Discovery is 49 bytes; appearance chunks stay
  126/94, host chat 197, client chat 184. All are below the 1200-byte receive/send bound.
- Roster, identities, peers, chat acceptance/rate state and per-recipient 16-line queues use six slots.
  Appearance ACKs are a 6×6 matrix; each owner's fragment mask still has only two bits. No four-player
  bitmask was retained: participant grid masks fit six bits (one-based grid validation uses bits 1..6).
  Four-wheel, IPv4, paint and vinyl arrays keep their independent four-element meanings.
- Race opponents, driver/progress arrays, car visuals/textures, sound and results already have five
  opponent slots / six total cars (`N_RACE_AI=5`, `RR_MAX_CARS=6`). Each remote owns its candidate,
  texture handles, paint atlas, smoke, exhaust and event counter; textures are not indexed modulo four.
  `main.c` now checks these bounds at compile time. No per-frame allocations were added.
- On this 64-bit build, two additional smoke objects cost **2,376,184 bytes**, two exhaust objects
  **170,112**, counters **8**: **2,546,304 bytes** fixed effect storage. Two extra transport slots
  cost **7,120 bytes** under the current wire schema (including queues and ACK matrix). Existing
  five-opponent simulation/model descriptors were already reserved; their array sizes do not grow.
- Live model/texture payloads are additional and asset-dependent. Each extra model retains its CPU
  mesh buffers and GPU vertex/normal/index/optional colour buffers; compressed source archives and
  texture decode buffers are freed after loading. GPU mesh bytes are 32 per uploaded vertex + 2 per
  index + optional 4 per coloured vertex (using rounded wheel vertex counts). No shared-texture cache
  is introduced. The installed DDAY 350Z texture audit gives **5,359,648 bytes native** or
  **6,064,124 bytes decoded RGB(A)** for two additional copies including **2,097,152 bytes** of
  non-mipmapped paint atlases. These are sample payload counts, excluding geometry, other effect
  textures, driver overhead and load-time peaks; they are not a universal per-car memory estimate.

Socket tests now cover six joins, seventh refusal, sixth-slot leave/rejoin, all-sender room chat,
all-owner appearance relay, URL racing/results and shrinking the retained room to four before changing
mode. They are compiled for the owner and are **not run** here. Socket-free protocol checks cover
six-owner appearance/chat, catalogue-independent kind transport, atomic edit refusal, all-six posed
snapshot size, results/ties and failures. Front-end checks cover six authored names, selecting player
six for Kick, catalogue-free list **6/6**, refusal notice and ready/loading launch with six humans.

Validation: `. ../env.sh; ../re-tools/fastbuild.sh "$PWD"` returned **0**, with **zero warnings**
on the final incremental build. Recompiling `main.c` earlier reported its three existing track-path
truncation warnings. Final socket-free LAN, front-end, race, installed-field and visual checks pass;
the protocol suite also passes UndefinedBehaviorSanitizer. AddressSanitizer could not initialize
its shadow-memory mapping in this environment, so no ASan result is claimed. The installed dressed
stand-in's `--no-sockets` check passes. No original/game runtime, renderer, sockets or two-machine
session was run. No commits or branch changes were made.
