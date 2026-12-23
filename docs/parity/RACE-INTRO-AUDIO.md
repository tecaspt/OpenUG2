# Race intro audio

Retail addresses below refer to `speed2.nocd12.exe`, SHA-256
`f9dd86c054878ce6276beb07c1fd61874f7a1e4bf1f241b084c65b73e24168a7`.
This is a static clean-room description; no game execution was used.
Bank offsets are relative to `speech/nisaudio.big` in `SDATA/sdat.viv`.

## Event tracks

`nis_events_parse` retains frame, one-based car slot and all parameters for
`CAR_AUDIO_PATTERN`, `SEQ_CAR_NITRO`, `CAR_TRIGGER_EFFECT` and
`SEQ_CAR_BURNOUT`, alongside existing shop door events. Text is size-bounded,
accepts CRLF and an unterminated final line, and preserves authored order.
Tracks are **not sorted**: dispatch by crossed frame interval, examining every
row, rather than stopping at the first future row. Simultaneous rows retain
file order. There are 128 available entries; the installed tracks fit.
Scene 28 has no event-track file in the installed corpus.

The retail parser is `0x432d00`. Event 1's car/effect/float/integer fields
are decoded at `0x432d38–0x432d6e`; effect-name decoding at `0x430c90`
gives `CARFX_NITRO=10` and `CARFX_NOS_BLOWOFF=13`. The dispatcher
`0x4392ee–0x439398` stores those effect controls per car. Sequence
macros are expanded by `0x430dc0` (nitro) and `0x430ea0` (burnout),
called at `0x432f33` and `0x432f71`. The port retains their source float
in `NisEvent.value`; it does not pretend the burnout argument is intensity.
Event 13's final float is truncated to integer by `0x439578–0x43958b`.
`NisEvent.param` preserves that existing behavior.

**Unproven / not implemented:** exact macro expansion timing, effect envelopes,
spatial nitro purge samples and tire/burnout synthesis. Parsing these cues
does not itself play their effects. Hydraulic, screen flash and torque cues
remain outside this parser's supported set. Burnouts occur in multiple tracks,
not only scene 13 (the earlier plan's corpus claim was incomplete).

## Engine patterns

`audio_nis_engine_sample(pattern, update, &rpm, &load)` is pure.
`audio_nis_engine_step(pattern, update)` publishes the same result to the
existing player engine. `update=0` is the event's first audio update; use
elapsed 60 Hz audio ticks, not authored 30 Hz frames. The existing shop
behavior and terminal idle decay are retained, including the repeated last
sample before decay. See [shop engine evidence](M9-NIS.md#9-shop-nis-engine-patterns).

The switch at `0x46fa95–0x46fc17`, jump table `0x46ff64`, supplies:

| Pattern | Table VA | Intervals | Selection branch |
| --- | --- | ---: | --- |
| 5 | `0x7f0328` | 27 | `0x46faff` |
| 6 | `0x7f0398` | 22 | `0x46fb18` |
| 7 | `0x7f03f8` | 19 | `0x46fb31` |
| 8 | `0x7f0448` | 67 | `0x46fb4a` |
| 10 | `0x7f0640` | 34 | `0x46fb7c` |
| 11 | `0x7f06d0` | 30 | `0x46fb95` |
| 12 | `0x7f0750` | 29 | `0x46fbab` |

Every table has one additional lookahead endpoint. Each four-byte row is
u16 little-endian sound RPM, u8 throttle percent, unused zero byte.
The unpacker/interpolator at `0x46fd07–0x46fde1` is shared with patterns
3 and 4: four updates per linear knot interval, first phase 1/4.
`src/audio.c` contains the numeric rows, with their retail source addresses.
The tests pin first sample, knot boundary, interior sample, terminal repeat,
decay and settled idle for all seven added tables.

**Limit:** the existing single engine publishing function is for the player's
car. Sample controls independently for opponents; do not overwrite the player
engine once per opponent. Pattern parameter semantics outside the documented
consumer remain unresolved. Patterns 1, 2, 9 and 13 onward are not added.

## Start stream selection

Scene names are registered consecutively at `0x45b196–0x45b1dd`.
`0x484858–0x4848d5` maps IntroNis01..28 to `1 << (scene-1)` using the
mask table at `0x7ed068`. At `0x4847b1–0x484840`, effective camera
selector 0 maps to bit 13; selectors 1..13 map to bits 0..12.
The third mask is 4 if retail race-options field `+0x1c` equals 3,
otherwise 1 (`0x484840–0x484855`). The meaning of that field is **unproven**;
the API deliberately exposes its literal comparison, not a guessed mode name.
The call at `0x484a60` submits these masks through `0x45a6d0`.
The CSI/EVT selector is `NIS_Select_Start`, event `0x4023`, as described in
[career speech](CAREER-SPEECH.md).

The indexed event is at `nisaudio.idx+0x108`, length `0x248`; its base
is `0x102ee00`. There are 112 five-byte entries at record +12, each
big-endian u16 offset **in 2048-byte units**, then three selector bit numbers.
This differs from event `0x4024`'s 512-byte units. `speech_intro_offset`
resolves exact tuples without an invented fallback; `speech_load_intro`
uses the existing stereo EA-XA reader and 44.1 kHz mono mixer conversion.
Unavailable tuples/assets return failure/NULL.

The following table covers all scene/camera rows; each cell is
`big offset / zero-based SCHl ordinal`. Column R0 uses third bit 0;
R2 uses bit 2 (the literal comparison above). Camera is the **effective**
selector, before the bit mapping, not necessarily the authored track number.

| Scene | Effective camera | R0 offset / stream | R2 offset / stream |
| --- | ---: | --- | --- |
| 01 | 0 | `0x1172600` / 20 | `0x120f600` / 21 |
| 01 | 1 | `0x126de00` / 22 | `0x130ae00` / 23 |
| 02 | 0 | `0x1373600` / 24 | `0x13fa600` / 25 |
| 02 | 1 | `0x144d600` / 26 | `0x14db600` / 27 |
| 02 | 2 | `0x1535e00` / 28 | `0x15c3600` / 29 |
| 03 | 1 | `0x161d600` / 30 | `0x16aae00` / 31 |
| 03 | 2 | `0x1704e00` / 32 | `0x1797e00` / 33 |
| 03 | 3 | `0x17f6e00` / 34 | `0x188c600` / 35 |
| 05 | 0 | `0x18ede00` / 36 | `0x1981600` / 37 |
| 06 | 0 | `0x19dbe00` / 38 | `0x1a6e600` / 39 |
| 06 | 1 | `0x1acce00` / 40 | `0x1b61600` / 41 |
| 06 | 2 | `0x1bc2600` / 42 | `0x1c59e00` / 43 |
| 07 | 1 | `0x1cbd600` / 44 | `0x1d44600` / 45 |
| 08 | 0 | `0x1d97600` / 46 | `0x1e18e00` / 47 |
| 08 | 1 | `0x1e64600` / 48 | `0x1eeb600` / 49 |
| 08 | 2 | `0x1f3ee00` / 50 | `0x1fcae00` / 51 |
| 08 | 3 | `0x2023600` / 52 | `0x20a5600` / 53 |
| 08 | 4 | `0x20f3600` / 54 | `0x217ce00` / 55 |
| 08 | 5 | `0x21d3600` / 56 | `0x225de00` / 57 |
| 08 | 6 | `0x22b4e00` / 58 | `0x2333600` / 59 |
| 08 | 7 | `0x237ee00` / 60 | `0x23fee00` / 61 |
| 10 | 0 | `0x244b600` / 62 | `0x24dd600` / 63 |
| 10 | 1 | `0x2536600` / 64 | `0x25c8600` / 65 |
| 12 | 0 | `0x2621600` / 66 | `0x26b9e00` / 67 |
| 12 | 1 | `0x271a600` / 68 | `0x27b7600` / 69 |
| 12 | 2 | `0x281a600` / 70 | `0x28bb600` / 71 |
| 12 | 3 | `0x291a600` / 72 | `0x29ae600` / 73 |
| 12 | 4 | `0x2a04e00` / 74 | `0x2a9f600` / 75 |
| 12 | 5 | `0x2b01600` / 76 | `0x2b90600` / 77 |
| 12 | 6 | `0x2be5e00` / 78 | `0x2c84600` / 79 |
| 12 | 7 | `0x2ce3600` / 80 | `0x2d79e00` / 81 |
| 12 | 10 | `0x2dd3600` / 82 | `0x2e5de00` / 83 |
| 13 | 0 | `0x2ea6600` / 84 | `0x2f37e00` / 85 |
| 13 | 1 | `0x2f95600` / 86 | `0x301c600` / 87 |
| 13 | 2 | `0x306fe00` / 88 | `0x30fa600` / 89 |
| 13 | 3 | `0x3150e00` / 90 | `0x31e3e00` / 91 |
| 13 | 8 | `0x3242e00` / 92 | `0x32c2600` / 93 |
| 13 | 10 | `0x330d600` / 94 | `0x3381e00` / 95 |
| 14 | 0 | `0x33c2e00` / 96 | `0x3462600` / 97 |
| 14 | 1 | `0x34c8e00` / 98 | `0x355fe00` / 99 |
| 15 | 0 | `0x35bde00` / 100 | `0x3658600` / 101 |
| 15 | 1 | `0x36b4600` / 102 | `0x3754e00` / 103 |
| 19 | 0 | `0x37b7e00` / 104 | `0x384be00` / 105 |
| 20 | 0 | `0x38a6e00` / 106 | `0x3941e00` / 107 |
| 20 | 1 | `0x39a3e00` / 108 | `0x3a3de00` / 109 |
| 20 | 2 | `0x3a9ee00` / 110 | `0x3b34600` / 111 |
| 21 | 0 | `0x3b90e00` / 112 | `0x3c1be00` / 113 |
| 21 | 1 | `0x3c73e00` / 114 | `0x3d06e00` / 115 |
| 22 | 0 | `0x3d66600` / 116 | `0x3e02e00` / 117 |
| 24 | 1 | `0x3e65e00` / 118 | `0x3f02e00` / 119 |
| 25 | 0 | `0x3f69e00` / 120 | `0x3ff6e00` / 121 |
| 26 | 1 | `0x4050e00` / 122 | `0x40da600` / 123 |
| 26 | 2 | `0x412ae00` / 124 | `0x41b2e00` / 125 |
| 27 | 0 | `0x4201600` / 126 | `0x4285e00` / 127 |

The first four rows repeat tuple `(28,17,2)` and point to streams 16–19;
they are outside the shipped IntroNis01..28 / effective-camera range. Their
selection purpose is **unproven** and the function deliberately does not choose them.
Scenes without a row do not have a proven direct stream selection.

**Camera context:** retail adds 4 or 8 to the incoming camera on some paths
(`0x48473e–0x4847ae`). A non-null global `0x863470` adds 4 only when its
byte +0xd is 1. Otherwise, when that global is null, audio-manager +0x84==1
or global `0x850078` equals 8/0x200 adds 8; a player-car +0x8c value
9/14/21 adds 4. Other paths leave the camera unchanged. Those context fields'
port equivalents are **unproven**. Callers must supply the effective value;
blindly passing authored track zero on every context is not established parity.

## Skip and end

The loader submits the selected scene/track at `0x435cd1–0x435ce8`.
A skip at `0x43b460` calls `0x479200` (`0x43b471`) and seeks to countdown
via `0x43af80` (`0x43b4a5`). Contrary to the earlier shorthand "stop scene
audio", `0x479200` only sets a pending flag at `0x82bc49`.
The consumer `0x475394–0x4753ce` waits for flag `0x82bc4a`, checks audio
completion through `0x45ad40(7)` and clears both flags. The ready path
`0x475348–0x47537c` instead invokes `0x46cd20`, which resubmits the saved
scene/camera masks with third mask 4 and audio request 7. Thus the R2 column
also participates in the skip transition, not just initial selection.

**Unproven:** exactly when the flags are raised relative to skip, how much
original audio overlaps that transition, and a frame-A forced audio stop.
`0x45ad40` handles stream completion; it is not evidence that scene frame C
or B stops the stream. The port loader returns a finite clip that ends at its
own decoded EOF. For now the caller should explicitly `speech_stop` on skip,
scene end/race exit and teardown, and destroy when no longer needed. This is
a conservative integration policy, **not a proven reproduction of retail's
asynchronous skip handoff**. Do not stop merely because the camera reaches C.

## Validation

`make -j2` builds the port without running it. `make tests` includes event
corpus tests and numeric engine checks; `make speech-test-run` checks synthetic
selector bounds, native retail intro decoding in both variants, and stop
bookkeeping. All scratch files and logs stay under `build/scratch`.
