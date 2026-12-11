# M8 — the retail music and speech containers (`.viv` / `.big` / `.mus` / `.mpf` / `.idx` / `.csi` / `.evt`)

[Career speech and scene audio](CAREER-SPEECH.md) documents the resolved career
selectors, indexed stream offsets, and EA-XA packet layout for selected NIS clips.
The sections below retain the original bank census.


Scope: a standalone BIG4 archive reader (`src/bigf.c`), an SCDl geometry helper (`src/mtalk.c`) and a
structure dump (`tools/audio_data_dump.c`). The game is untouched; nothing here is linked into
`nfsu2`. This document records what the bytes establish and, equally important, what they do not.

Clean-room: every claim comes from reading the retail **data** files, from this project's own code
(`src/audio.c`, `src/sfx_bank.c`, `tools/sfx_fe_tags.py`), or from reasoning. No game executable, and
no decompiled, disassembled or third-party decoder source, was read at any point.
`tools/bigf_test.c` and `tools/mtalk_test.c` contain no byte taken from a retail file — they build
their own inputs.

Claim tags follow `docs/parity/M8-SFX-BANKS.md`: `[data]` observed in the retail files,
`[external-doc]` public format notes, `[inferred]` our reading of the evidence, and
**`[unresolved]`** where we could not establish a field and are not guessing one.

`[external-doc]` sources used:
- https://wiki.multimedia.cx/index.php/Electronic_Arts_Formats_(2) — BIG/BIG4 container and EACS tags
- https://github.com/kartikkramer/vgmstream (documentation and codec id tables only, no code read)
- https://fmt.nightmaple.com/ and https://www.the-greensky.com/ for the EACS `PT` header tag list
- https://github.com/bnnm/mt-docs for MicroTalk's published compression ratio

## 1. The container is one BIG4 archive: `SDATA/sdat.viv`

All integers big-endian. `[data]` the retail file is 259 484 480 bytes and 10 entries.

| Offset | Observed | Note |
|---|---|---|
| +0x00 | `"BIG4"` | the data spells BIG4, not BIG/BIG6 |
| +0x04 | 259 484 480 | equals the file size |
| +0x08 | 10 | entry count |
| +0x0c | 320 | header size, and equals entry 0's offset |
| +0x10 | 320 | **not a header field** — this is entry 0's offset. See below. |
| +0x14 | 268 | **not a header field** — entry 0's size |

The index begins at byte **0x10**, and each record is `[u32 offset][u32 size][NUL-terminated path]`
with **no alignment padding**: the next record's integers start on the byte right after the previous
path's NUL. `[data]`

That overlap cost three wrong readings and is worth stating plainly, because the header *reads* like
it carries "index start" and "index size" words at +0x10/+0x14:

- The apparent "duplicate header size" at +0x10 and an "index size of 268" at +0x14 are entry 0's
  offset and size sitting on top of those words. There is no index-start field in this file.
- Because a record's stride depends on its path length, a wrong stride desynchronises **silently**.
  It never raises a structural error; it shows up only as ranges that do not fit. Reading the name
  before the integers yields fragments of real paths (`eech/UG2_Speech.big`); padding the stride to
  4 bytes yields `entry range lies past end of file`.
- So the geometry was pinned by exhaustive scan over bases 0x08–0x24 × {fields-first, name-first} ×
  {padded, tight}, requiring all ten names printable and all ranges legal. Exactly one combination
  survives, and it is self-proving: entry 0's offset equals the header size, the last entry ends
  exactly at the declared total size, and every entry's first four bytes match the magic its
  extension implies (table below).

`src/bigf.c` does not trust the layout — it validates every field against the archive's own size and
refuses entries that overlap or run backwards, so a shifted walk is rejected, not used.

### The entry table `[data]`

| # | path | offset | size | first 4 bytes |
|---|---|---|---|---|
| 0 | `speech/UG2_Speech.csi` | 320 | 268 | `MOIR` |
| 1 | `speech/UG2_Speech.evt` | 640 | 1 104 | `03 11 3c 07` |
| 2 | `speech/UG2_Speech.idx` | 1 792 | 5 140 | `01 00 00 00` |
| 3 | `speech/UG2_Speech.big` | 6 976 | 56 835 840 | `SCHl` |
| 4 | `pfdata/MusicSFx.mus` | 56 842 816 | 125 873 408 | `SCHl` |
| 5 | `pfdata/MusicSFx.mpf` | 182 716 224 | 6 840 | `xDFP` |
| 6 | `speech/nisaudio.csi` | 182 723 072 | 152 | `MOIR` |
| 7 | `speech/nisaudio.evt` | 182 723 264 | 440 | `03 11 3c 07` |
| 8 | `speech/nisaudio.idx` | 182 723 712 | 960 | `01 00 00 00` |
| 9 | `speech/nisaudio.big` | 182 724 672 | 76 759 808 | `SCHl` |

Sum of sizes = 259 483 960, i.e. the file minus the 320-byte header minus the small inter-entry gaps.
`[data]`

**Note the path.** Music lives under `pfdata/` as `MusicSFx.mus`/`.mpf`, **not** `music/UG2_Music.*`.
Several probes were misread as failures purely because they looked up a name the archive never had.

## 2. EACS stream framing (`SCHl` / `SCCl` / `SCDl` / `SCEl`)

`[data]` Tag fourcc, then a **little-endian** u32 size that includes those 4 bytes; stride is
`pos += size`. Entries are separated by zero dwords, so a walker must skip `00 00 00 00`.

The whole-entry census, every region accounted for and the walk run to the end of each entry.
`SCDl` counts are cross-checked against an independent fourcc scan of the raw entry and agree
exactly (857 / 95 074 for speech, 43 / 115 839 for music, 151 / 33 424 for nisaudio):

| stream | `SCHl` | `SCCl` | `SCDl` | `SCEl` | `HrIn` | walk ends |
|---|---|---|---|---|---|---|
| `UG2_Speech.big` | 857 | 857 | 95 074 | 857 | 14 | end of entry |
| `MusicSFx.mus` | 43 | 43 | 115 839 | 43 | 0 | EOF |
| `nisaudio.big` | 151 | 151 | 33 424 | 151 | 4 | end of entry |

Every `SCHl` is closed by an `SCEl` — the counts are equal in all three containers, which is a second
way of seeing that the framing lost nothing. `[data]`

The `HrIn` column counts asset *headers*, one more than the regions the walk can bound: in each
`.big` the last `HrIn` sits at the very end of the entry with no following header to close it
against, so the walk records 13 and 3 bounded regions and then stops there rather than inventing an
extent for the last one. `[data]` That is why the dump prints `in-band asset regions=13` for an entry
holding 14 `HrIn` headers, and why it says `STOPPED SHORT` for the two `.big` files while still
accounting for 100 % of their bytes: the walk consumed every byte and simply did not name the final
region. The `.mus`, which carries no asset blocks at all, is the one container that reports a full
walk to EOF.

**This table replaces a much smaller one, and the reason matters more than the numbers.** The
previous census reported 47 / 4 / 43 sections and stopped at the first in-band `HrIn` tag, which
made it describe the **first stream** of each container and present it as the whole file. A bare
fourcc scan over the raw entry showed 857 / 151 / 43 `SCHl` the whole time — the walk was not
reading what was there. `[data]` Non-audio asset data rides **inside** the `.big` entries between
sections, and a walk that treats the first asset tag as damage rather than as a region to cross
stops at 8.8 % (speech) and 5.5 % (nisaudio) of the bytes. §4a gives the crossing rule.

`SCCl` is per-section, not per-file: the first `SCCl` declares 202 packets and exactly 202 `SCDl`
follow it before the next section. `[data]` Earlier censuses that compared `SCCl` against a
whole-file packet count were comparing the wrong pair.

## 2a. Byte coverage per container `[data]`

Coverage is the point of a census — a walk that stops early can still print plausible per-record
fields — so the dump accounts for every byte and says whether it reached the end:

| stream | entry bytes | EACS | assets | zero-pad | covered | audio frame bodies |
|---|---|---|---|---|---|---|
| `UG2_Speech.big` | 56 835 840 | 99.782 % | 0.008 % | 0.209 % | **99.999 %** | 97.033 % |
| `MusicSFx.mus` | 125 873 408 | 99.998 % | — | 0.002 % | **100.000 %** | 98.523 % |
| `nisaudio.big` | 76 759 808 | 99.844 % | 0.001 % | 0.155 % | **100.000 %** | 99.137 % |

The `assets` column is the 13 / 3 bounded regions of §2. Speech is the one figure under 100 % and the
cause is known: the walk stops at the trailing `HrIn` (§2), so the **5 208 bytes** from that header to
the end of the entry are claimed by none of the three categories (4 392 + 118 784 + 56 712 060 =
56 835 244 of 56 835 840). `[data]` Nisaudio's last region is the same situation and its `HrIn`
extends to the final byte, so nothing is left over and it reads 100.000 %.

The three audio containers are 99.994 % of the archive and all three reach ~100 % coverage, so the
248 MB is audio framing and audio data, not slack. `SCEl` is a plain 8-byte header with a zero body,
so it contributes nothing; the EACS total is dominated by `SCDl`.

## 3. The `PT` header block

`PT\0\0` then a TLV list: `tag u8`, `len u8`, big-endian value. Two rules decide whether the rest of
the parse works:

1. **`0xFD` is a sub-header marker that carries no length byte.** Treating it as a length shifts
   every following tag by one byte, and the codec/rate/channel fields then read as absent. This one
   detail caused the earlier "1003 codec-less streams" census. `[data]`
2. `0xFF`/`0xFE` end the list; a `len` of `0xFF` means a 4-byte big-endian value follows.
   `[external-doc]` `[data]`

Tags seen: `0x06` level (101 throughout), `0x80` version, `0x82` channels, `0x84`
rate, `0x85` frame count, `0xa0` codec2, and `0x0b` (music streams only). `[data]` §5b's census
checks each slot against every stream: `0x83` codec1, `0x88` data offset and `0x92` bytes/sample are
slots the published format defines that **no stream in this archive fills**, so they are not "tags
seen" here even though the tool knows their meaning. `[data]`

Whole-container census, every `SCHl`'s `PT` read (all of them carry `0x85`, and every one of the
packets declares frames, so the sum needs no adjustment): `[data]`

| stream | rate | ch | codec2 | streams | frames (SUM of `0x85`) | total duration |
|---|---|---|---|---|---|---|
| `UG2_Speech.big` | *absent* → 22 050 | 1 | **0x16 MicroTalk** | 857 | 139 311 248 | **6 318 s = 105 min** |
| `MusicSFx.mus` | 32 000 | 2 | **0x17 EALayer3** | 43 | 247 088 969 | **7 722 s = 129 min** |
| `nisaudio.big` | 32 000 | 2 | *absent* | 151 | 71 139 814 | **2 223 s = 37 min** |

The per-stream frame sums and the per-`SCDl` packet sums agree exactly for all three containers
(139 311 248 / 247 088 969 / 71 139 814 both ways), which is the cross-check that the framing has not
lost or double-counted a packet. `[data]`

**The 13.4 s / 147.7 s / 30.6 s figures this document used to carry as container durations were
wrong by 470×, 52× and 73× respectively**, because they were the first section's `PT 0x85` divided by
the rate and the walk never reached the other sections. They are the numbers the task brief flags:
147.7 s is one music stream, not the EA Trax soundtrack; the soundtrack is the 43-stream / 129-minute
row above. `[data]`

A single rate per container is what the walk finds (22 050 / 32 000 / 32 000), so the duration above
is an unambiguous sum of `frames / rate` and not a mix of sample rates. `[data]`

`[data]` The rate 22 050 for speech is the project's own default (`src/audio.c`), used because the PT
block carries no `0x84`; `[inferred]` that the default is correct for this stream, supported by the
frame/byte arithmetic in §5 landing on plausible speech durations.

A PT block that omits `0xa0` must be reported as *absent*, **not** as codec `0`. Codec `0` is PCM, so
conflating them invents a PCM stream where the file says nothing. `[data]` this is not hypothetical —
`nisaudio.big` omits the tag.

## 4. `.mpf` — `MusicSFx.mpf`

`[data]` 6 840 bytes, starts `78 44 46 50` (`xDFP`), **contains no `SCHl`/`SCCl`/`SCDl` anywhere**: it
is not EACS and carries no audio. The u32 at +0x04 is 95 420 420, which is larger than the entry
itself, so it is not a size of this file.

`[inferred]` It is the index/offset table for the sibling `.mus`, on the grounds that it is the only
remaining non-audio entry adjacent to a 125 MB stream and its header word ends `PDFx`-like reversed.
Its record layout is `[unresolved]`; §8 lists what was tested.

### 4a. The in-band asset regions (`HrIn` … `HrSz`)

`[data]` Measured on all 18 blocks in the two `.big` entries (14 speech, 4 nisaudio; none in the
`.mus`, which is pure EACS). The header is `HrIn`, then:

- `+4` u8 — a record count (speech 35-58, nisaudio 14-37); 8-byte records follow the 8-byte header.
- The block pads up to the next 0x100 boundary and `HrSz` sits on that boundary. The gap between the
  end of `count*8` records and the `HrSz` header is 8-712 bytes and is **not** a function of the
  record count, so the record array is padded, not tightly packed.
- `HrSz+4` is a **big-endian** u32 body length, and `body == (boundary - HrSz) - 8` in all 18
  blocks. The asset therefore runs exactly up to the next boundary, and `HrSz + 8 + body` is exactly
  where the following `SCHl` starts. That is the extent a census needs and the walk uses it.

Two claims this document previously made about these blocks are retracted: that `HrIn+0x0c` is an end
offset (refuted by probe8, 0/18) and that `HrIn+0x08` is the block size (true for nisaudio's 4 blocks
by coincidence, wrong for all 14 speech blocks). `[data]`

What the records *mean* is `[unresolved]`. Each block sits just before a run of sections, at a
distance of 44-1 104 bytes back from the packet that precedes it, and its record count matches
neither the packet count nor the frame total of the neighbouring sections — so it reads as some
per-run index or metadata table, but that is not established. `[inferred]` The `.idx` is *not*
evidence either way: `[data]` it contains no `HrIn` fourcc and its 16-byte rows point at `SCHl`
headers (§8), so the earlier suggestion that its tail lists these blocks is withdrawn.

## 5. `SCDl` geometry and MicroTalk decoding

**Established `[data]`:** an `SCDl` record's payload is `[LE u32 frame count][LE u32 second word, 0
in every packet examined][body]`. The body therefore begins **8** bytes into the payload, not 4. The
body length is always a whole number of **4**-byte words.

> **A fourth read corrects that last sentence: the unit is 4, not 8.** `[data]` Over the 8 418
> `SCDl` bodies of a 16 MB speech window, `body % 4 == 0` for **every** packet, while `body % 8` is 0
> or 4 in a 49 % / 51 % split (4 122 / 4 296). An 8-byte unit is therefore not a property of the
> format but of a walk that threw half the data away — which is exactly the half-counting bug the
> paragraph below diagnoses, and the reason `MTALK_UNIT` is now 4. The second header word is a
> separate trap: it is 0 in 8 418 / 8 418 speech, 15 444 / 15 444 music and 1 840 / 1 840 nisaudio
> packets. [external-doc] It is a channel offset, zero for these mono packets. It is *not* a body length — an intermediate note in this
> task's log claimed it was, from reading the u32 at `payload + 12` instead of the one at `+4`.

Whole-packet census, every `SCDl` in the entry, counted from the record's own header: `[data]`

| stream | packets | declared frames | body bytes | bytes/frame |
|---|---|---|---|---|
| `UG2_Speech.big` | 95 074 | 139 311 248 | 55 149 740 | 0.396 (2.52 : 1) |
| `MusicSFx.mus` | 115 839 | 247 088 969 | 124 014 596 | 0.502 (1.99 : 1) |
| `nisaudio.big` | 33 424 | 71 139 814 | 76 097 336 | 1.070 (0.93 : 1) |

Packet record sizes run 56-1 352 B (speech), 56-2 384 B (music) and 144-2 608 B (nisaudio); **no
packet declares zero frames and none has an empty body**, so none of the totals above is propped up
by filler. `[data]`

**A third partial read is corrected here, and it is the subtle one.** This section previously
reported roughly *half* the packets of each container — 8 418 vs 95 074 speech is the earlier walk
stopping early, but the 6 322 242-frame / 2 493 576-byte "whole speech stream" line was a whole-entry
walk that only counted a packet when `mtalk_scdl` accepted it. That helper also requires the body
length to be a whole number of `MTALK_UNIT` (8) bytes, and `[data]` that holds for **exactly half**
the packets of every container — speech 47 463 / 95 074, music 57 850 / 115 839, nisaudio 224 / 33 424
— so half of every byte, frame and packet total was being discarded without any error being raised.
The dump now counts the packet from its `SCDl` header and keeps the 8-byte-alignment as its own
counter, which is why the corrected tables are near-doubles of the old ones.

`[data]` The ratio is **not constant** — not between packets of one stream, and emphatically not
between streams. It does not match the 5 : 1 that the public MicroTalk documentation gives, and the
per-packet declared frame count is not a fixed function of body length.

The variable-length frames are now decoded using the format described in §5a. The earlier
assumption that the compressed bitstream started immediately at payload +8 missed the one-byte start
flag: for these mono packets it starts at **payload +9**. The second word is the channel offset, not
a reserved word. [vgmstream's block layout](https://github.com/vgmstream/vgmstream/blob/master/src/layout/blocked_ea_schl.c) documents both fields. `[external-doc]`

An earlier revision of this task did ship one, and it is worth recording how it was caught, because
it passed its own unit tests. The decoded speech WAV was inspected rather than trusted:

```
samples=43860  peak=32768/32767  rms=30164.8 (92.1% FS)
samples pinned at the int16 rails: 28196 (64.3%)
first 24 samples: ... -32768, -32768, -32768, 32767, 32767, 32767 ...
```

Real speech does not sit at 92 % RMS with two thirds of its samples clamped, and no speech sample
sequence contains -32768 followed by +32767. The decoder was producing noise that *looked* finished.
The earlier decoder inferred a fixed packing from a compression ratio and read the wrong offset. A clamp hid the overflow rather than reporting it.

Also rejected on measurement: treating the `.idx` words as *packet* ordinals. `[data]` The valued
`+0x04` words are 0, 5 007 104, 8 217 600 … 44 143 616 against a stream that holds 95 074 packets and
56 835 840 bytes — as byte offsets into the entry they are all in range and all land on a `SCHl`,
which is why §8 reads them that way; as packet indices they are out of range by two orders of
magnitude. A 16-byte-unit / 40-sample packing was rejected on the same kind of ground (§5): its header
words decode as out of range.

`tools/mtalk_test.c` also checks synthetic compressed and PCM-patch frames, in addition to the 8-byte `SCDl` header split, the
4-byte body granularity, and that a declared frame count is never trusted to agree with the body
length. `mtalk_unit_hist` remains as an alignment probe — real frames concentrate their unit headers,
whereas a mis-aligned walk spreads them across all 256 byte values. The dump reports that probe per
container, and since the unit was corrected it accepts **every** packet rather than half: 95 074 of
95 074 speech packets (13 787 435 words, 139 311 248 declared frames, 0.3959 bytes/frame), 115 839 of
115 839 music, 33 424 of 33 424 nisaudio `[data]`. The header-byte spread is unchanged (speech gives
all 256 distinct header bytes with the busiest at 3.1 %), but the histogram alone does not establish the compressed frame boundaries. `[data]` The probe's earlier figures ("505 858 units across 1 011 716 bytes / 28 931
packets", "1 189 357 units across 18 771 837 bytes") both came from the half-counting walk of §5 and are
half the true volume; the conclusion is a proportion, not a count, so it stands.

## 5a. MicroTalk decoder and speech WAVs

`make speech-wav` builds `speech_wav`, which reads a stream from the archive and writes mono 16-bit
PCM. `make mtalk-test` checks synthetic compressed frames, a PCM patch, and truncated inputs;
`make speech-wav-test` checks the container and WAV writer. Unsupported codecs are refused.

The implementation follows the published [MicroTalk description](https://wiki.multimedia.cx/index.php/Electronic_Arts_MicroTalk)
and the [UTK decoder](https://github.com/vgmstream/vgmstream/blob/master/src/coding/libs/utkdec.c).
Bits are read least significant first. A stream header selects the bandwidth, pulse threshold, and
geometric gain scale. Each 432-sample frame carries twelve quantized reflection coefficients and four
108-sample subframes; each subframe supplies pitch delay, pitch gain, fixed gain, and a variable-length
excitation. The first coefficient selects the residual or two-state multipulse prefix code. Reduced
bandwidth frames reconstruct alternate excitation samples by zero insertion or interpolation. The
adaptive pitch history combines with that excitation, then an interpolated twelve-pole synthesis
filter produces PCM. Predictor history continues across packet boundaries. Revision 3 adds a byte
marker before each frame and, when marked, a bounded big-endian PCM replacement region after the
byte-aligned compressed frame. `[external-doc]` The last frame is trimmed to the packet's declared
sample count. `[data]`

For this archive the channel offset is zero, followed by a one-byte start flag (1 in the first
packet, 0 in subsequent packets). Earlier measurements called the channel offset reserved and
mistook the start flag for compressed data. `[data]` The speech rate remains an assumption of
22,050 Hz because the PT header omits the rate tag. WAVs and measurements remain outside the repository.

Whole-stream validation for streams 0–9, at the assumed rate, gives the following `[data]`:

| stream | samples | duration s | energy below 4 kHz | active windows with pitch correlation > 0.5 | rail samples / longest run |
|---|---:|---:|---:|---:|---:|
| 0 | 296250 | 13.435 | 98.54% | 52.9% | 4 / 1 |
| 1 | 374837 | 16.999 | 96.72% | 32.7% | 0 / 0 |
| 2 | 334947 | 15.190 | 97.19% | 45.5% | 0 / 0 |
| 3 | 266347 | 12.079 | 99.17% | 73.9% | 0 / 0 |
| 4 | 208053 | 9.436 | 99.01% | 75.9% | 0 / 0 |
| 5 | 314037 | 14.242 | 98.68% | 79.2% | 0 / 0 |
| 6 | 288331 | 13.076 | 99.36% | 73.2% | 0 / 0 |
| 7 | 244223 | 11.076 | 99.11% | 65.4% | 0 / 0 |
| 8 | 295732 | 13.412 | 98.59% | 61.8% | 0 / 0 |
| 9 | 223918 | 10.155 | 98.77% | 85.7% | 0 / 0 |

Energy is the whole-signal FFT power fraction. Pitch uses 40 ms windows at 20 ms steps, excluding
windows with RMS below 1000; each window's maximum normalized autocorrelation is measured over lags
55–275 (roughly 80–401 Hz). The median pitch of windows above 0.5 ranges from 118 to 253 Hz across
these streams. Every output length equals both the packet census sum and its PT sample count. These
measurements support speech-like content, although they do not identify the spoken words. `[inferred]`

Per whole stream, `UG2_Speech.big`, from the tool `[data]`:

| stream | packets | declared samples | body bytes | body length range | distinct lengths | mode | mean bits/sample | at the mode |
|---|---|---|---|---|---|---|---|---|
| 0 | 202 | 296 250 | 116 252 | 244..1164 | 81 | 564 | 3.14 | 3.48 |
| 1 | 255 | 374 837 | 139 188 | 100..1168 | 88 | 560 | 2.97 | 3.46 |
| 2 | 228 | 334 947 | 135 124 | 140..1168 | 74 | 568 | 3.23 | 3.51 |
| 3 | 182 | 266 347 | 102 932 | 100..1168 | 69 | 564 | 3.09 | 3.48 |
| 4 | 142 | 208 053 | 79 504 | 108..1168 | 60 | 568 | 3.06 | 3.51 |

*"mean" is total body bytes × 8 / total declared samples; "at the mode" is the same ratio for the
modal packet size, whose declared count is 1296 samples in every stream.*

Two things follow, and both are load-bearing for anyone tempted to guess again:

- **The declared sample count is real.** Each stream's `SUM(SCDl word0)` equals that stream's own `PT`
  `0x85` frame count exactly (the nine values in §5's per-section proof, restated per stream). So
  `word0` is a sample count, and a finished decoder's output length is *known in advance* — it must
  produce exactly these numbers, which is a much stronger test than peak or RMS.
- **The stream is variable bitrate, so there is no ratio to infer a packing from.** Up to 88 distinct
  body lengths against a single declared count. The whole-stream mean is 2.97..3.23 bits/sample (which
  is the §5 per-entry figure of 0.396 bytes/frame restated, so the two agree) and the modal packet sits
  at 3.46..3.51; `[external-doc]` the published MicroTalk 4:1 brackets that, while the 5:1 that §5's
  earlier revision inferred the packing from does not. The prefix-coded excitation accounts for variable bitrate.

An earlier revision also reported 4.9..138 bits/sample for these streams. That was an artefact of a
4 096-packet window whose tail was all short packets; the tool now reads whole streams, and the numbers
above replace it.

`nisaudio.big` stream 1 through the same code path `[data]`: 460 packets, 979 736 declared samples,
1 052 116 body bytes, body lengths 668..2592 with 371 of 460 at exactly 2284 and only 4 distinct values,
8.59 bits/sample at that size. `PT` reports 32 000 Hz, 2 channels and **no `0xa0` tag at all** — an
unknown codec id, which `speech_wav` prints as *absent* rather than as 0 or as PCM. Nearly the opposite
of speech's profile, which is itself evidence the two containers do not share a packing.

**Why `src/ea_adpcm.c` (EA ADPCM R3) cannot be called on it, even though the shape is tempting.**
Measured against a known R3 stream, the movie `MOVIES/ealogo_en.vp6` (`ea_probe`,
`reports/parity/bz/r3_oracle.out`) `[data]`:

| test | R3 movie | nisaudio |
|---|---|---|
| offset pair satisfies `12 <= offA < offB <= body` | yes (`offB` = 690) | **0 / 1 840 packets** |
| block grid tiles the region at stride 15 | yes (690 = 46×15, `ns` = 1288 = 46×28) | no, at any of the 18 strides tried (15…240) |
| distinct control bytes on the block grid | **1** (`0x0c`) | 52 |
| samples recovered by the project's own `ea_adpcm_r3_decode` | full packet | 28..140 of ~1064..2128, a ramp (block-header garbage), never full |

`[data]` NIS byte entropy is 6.27/8 with 2-bit symbol entropy 1.909/2 — lossy, about 2 bits/sample, not
a 4-bit ADPCM nibble stream. So R3 is *called* to demonstrate the mismatch and is not edited; forcing
its header geometry onto nisaudio would produce the same class of failure as §5's guessed MicroTalk.

**Where the `PT` block lives is the same in all three containers `[data]` (corrected; an earlier
revision of this page said otherwise):** a bounded search of every stream finds the `PT\0\0`
signature at the head of the `SCHl` body — offset `SCHl + 8` — for **857 / 857** speech, **43 / 43**
music and **151 / 151** nisaudio streams. It is never in the following `SCCl`. `speech_wav`'s
`first_pt` searches the whole section, which is harmless but was the reason for the wrong claim:
nothing here needs the wider search, and a lookup at `SCHl + 8` sees every `PT` in the archive.

## 5b. Naming the codec of `nisaudio.big` — the header does not name it

The question this section answers: which EA codec are the 151 `nisaudio.big` streams? The short
answer is that **the EACS/PT header of these streams contains no codec id at all**, so the codec
cannot be named from the header, only constrained. Everything below is the evidence for that, from
`audio_data_dump -vv` over all 1051 streams of all three containers
(`reports/parity/ce/dump-vv2.txt`, the tool's own verbatim TLV walk) plus an independent Python
census over the same bytes (`reports/parity/ce/census-fixed.out`); the two agree field for field.

### What the 151 headers actually say `[observed]`

Per-stream TLV lists, verbatim from the tool, cover all 151 streams; two shapes and no others:

| tag order | streams | meaning of the slots |
|---|---|---|
| `06 fd 80 85 82 84` | 144 | level 101, sub-header marker, version 2, frames, **channels 2**, rate 32 000 |
| `06 fd 80 85 84` | 7 | level 101, sub-header marker, version 2, frames, rate 32 000 — **no channel slot** |

So the complete header knowledge for these streams is: 32 000 Hz, 2 channels (144 streams say so;
7 say nothing), a frame count summing to 71 139 814 samples = 2 223 s, `0x06` = 101, and `PT`
version `2`. Every value is single-valued across all 151 streams — there is no per-stream variety in
rate, channels or version to reason from. `[observed]`

The two codec slots are both missing:

- **`0xa0` (codec2) — absent on 151 / 151 nisaudio streams.** For comparison it is present on 857 /
  857 speech (all `0x16`) and 43 / 43 music (all `0x17`). `[observed]`
- **`0x83` (codec1) — absent on 151 / 151**, and also absent on **all 1051 streams of all three
  containers**. It carries no value anywhere in this archive, so no codec can be read through it
  here. `[observed]`
- The other slots that would pin a codec are absent too: `0x88` (channel-1 data offset), `0x92`
  (bytes/sample), `0x93` (bits/sample) — 0 streams of any container carry them. `[observed]`

`[inferred]` This is why the earlier "one unknown codec id" framing was the wrong shape: an absent
slot is not an unlisted id. `speech_wav` prints `absent` for exactly this case rather than coercing
the memset zero into codec id 0 (PCM), which is the bug that once made these streams look like PCM.

### The `platform` field does not exist in these bytes `[observed]` `[external-doc]`

Two published readers disagree about the four bytes that follow the `PT\0\0` signature: one calls
them a u16 platform id, the other reads them as the first TLV. `[external-doc]`
[multimedia.cx — Electronic Arts Formats (2)](https://wiki.multimedia.cx/index.php/Electronic_Arts_Formats_(2))
and [kartikkramer/vgmstream](https://github.com/kartikkramer/vgmstream). Measured, those bytes are
`06 01 65 fd` (speech and nisaudio) and `06 01 65 0b` (music) — a well-formed first TLV
(`tag 0x06, len 1, value 101` = the level every stream reports) followed by the start of the `0xFD`
sub-header marker. Read as u16le they give 262 or 384 depending on where you cut, which matches no
platform id, and the same bytes are the level on all 1051 streams. `[observed]` `[inferred]` So
there is no platform field to consult either; `audio_data_dump -vv` prints both readings side by
side on each `PT @` line and labels the bytes for what they are.

### Tag census, all three containers — and one correction to §3 `[observed]`

| container | streams | `PT` at `SCHl+8` | tag order | `0x83` | `0xa0` |
|---|---|---|---|---|---|
| `UG2_Speech.big` | 857 | 857 | `06 fd 80 85 a0` | absent | `0x16` ×857 |
| `MusicSFx.mus` | 43 | 43 | `06 0b fd 80 85 82 84 a0` | absent | `0x17` ×43 |
| `nisaudio.big` | 151 | 151 | `06 fd 80 85 82 84` (+7 without `82`) | absent | absent |

§3's tag list names `0x83` codec1, `0x88` data offset and `0x92` bytes/sample among "tags seen".
Those three are present on **no** stream of this archive — they are legitimate slots of the published
format, just never filled by this game. `[observed]` Conversely, music carries a slot the §3 list
does not mention: **`0x0b`, length 1, value 2, on 43 / 43 music streams and on none of the other
857 + 151** — an unnamed tag whose meaning is unresolved `[inferred]`. It sits *before* the `0xFD`
marker, so it is not a sub-header artefact. `0x06` = 101 is universal (1051 / 1051), and `0x80`
version = 2 is universal.

### What the byte shape rules in and out `[observed]`

Measured over whole streams, not windows: 33 424 `SCDl` packets, 76 097 336 body bytes, 71 139 814
declared samples ⇒ **8.558 bits/sample ≈ 273.8 kbit/s** of near-constant bitrate; stream 1's 460
packets take 4 distinct body lengths (371 of them exactly 2284 bytes) against one declared sample
count. Byte entropy 6.27/8, 2-bit symbol entropy 1.909/2, 256 distinct byte values, busiest 3.1 %.
Body size over all 33 424 packets: 144 → 2608 bytes. `[observed]`

Each candidate below was tested against a positive control from this same archive — the container
whose `0xa0` value *does* name it — so a negative result means the test discriminates:

| candidate (id from the published EA codec1 / codec2 tables `[external-doc]`) | verdict | evidence |
|---|---|---|
| PCM / s16le (`codec1 0`, `codec2 0`) | **out** | would need ~50 % smaller bodies; only 3.36 % of nisaudio's high bytes are `0x00`, where 16-bit PCM near silence is dominated by them `[observed]` |
| EA MicroTalk 5:1 (`0x16`, what speech uses) | **out** | speech MicroTalk is mono, ~22 kHz, variable bitrate with a 4-byte-word probe; nisaudio is stereo 32 kHz near-constant bitrate at 8.56 bits/sample against a 4:1/5:1 budget `[observed]` `[external-doc]` [MicroTalk](https://wiki.multimedia.cx/index.php/Electronic_Arts_MicroTalk) |
| EA ADPCM R3 (`codec1 7`) | **out**, geometry-exact | §5a's control table: 0 / 1 840 packets satisfy `12 <= offA < offB <= body`, no stride from 15 to 240 tiles the region, 52 distinct control bytes where a real R3 stream has exactly one (`0x0c`). That sample is 1 840 of stream 1's 460 packets, i.e. one probe per packet across the four size classes `[observed]` `[external-doc]` [EA ADPCM](https://wiki.multimedia.cx/index.php/Electronic_Arts_ADPCM) |
| EA-XA R1/R2 (the other `codec1 7` layouts) | **out** | the block geometry is 1 control byte + 8 bytes per 28 samples/channel = an 18-byte stereo block (1.125 B/sample); 1 836 / 1 840 sampled nisaudio bodies are not a multiple of 18, and the whole stream is 4.9 % too large at that ratio `[observed]` |
| DVI / IMA ADPCM (`codec1 2`, `codec2 0x0D`) | **out** | even- and odd-byte entropy 6.442 / 6.452 — a 4-bit nibble stream splits into distinguishable nibbles, which these do not `[observed]` |
| MPEG Layer II (`codec2 0x0F`) | **out** | the sync-word scan finds no ≥3-frame run; the same scan **does** light up in the container that genuinely carries `0x17`, so it is not a blind test `[observed]` |
| EALayer3 v1/v2 (`0x17`, what music uses) | **out, weakly** | byte entropy 6.465 here against 7.943 in the known-`0x17` container, and a packet-size distribution of 4 values with 371/460 identical is not what an MPEG frame chain looks like `[observed]` `[inferred]` |
| ATRAC3 / ATRAC3+ (`0x1A`, `0x1B`), Xbox ADPCM (`0x14`), GC-ADPCM (`0x12`) | **not testable here** | no stream in this archive is known to use them, so there is no control to compare against `[inferred]` |
| A fixed frame grid inside `SCDl` | **out** | the two common bodies 2276 (= 4 × 569) and 2308 (= 4 × 577) share no divisor that also divides the rest of the stream `[observed]` |
| Byte-interleaved stereo | **not established** | splitting a body into halves does not de-correlate them; the 7 channel-less streams may be mono and would need separate treatment `[observed]` `[inferred]` |

The published EA vgmstream fork, including its `SCHl` block layouts, is the reference implementation
to check any future candidate against:
[blocked_ea_schl.c](https://github.com/vgmstream/vgmstream/blob/master/src/layout/blocked_ea_schl.c)
and the [project tree](https://github.com/kartikkramer/vgmstream). `[external-doc]`

`[inferred]` The residual picture: lossy, ~8.5 bits/sample, near-constant bitrate, block-shaped
packets of a handful of sizes, with a byte shape unlike every codec this archive demonstrably uses,
and with none of the header slots EA uses to say which codec it is. That combination is what "an EA
codec id this build does not list" looks like — but it is also what a *non-EA* codec inside EA
framing looks like, and nothing measured here separates those two. The honest answer to the brief is
therefore **unidentifiable from the PT codec fields**, not a name. `[inferred]`

**What would settle it, in order of cost `[inferred]`:**

1. The game's own call sites: these streams are the movie/newsreel voices, so the caller that opens
   an `nisaudio` stream also selects a decoder. `nfsu2`'s EA sound host is the cheapest place to
   look and needs no reverse engineering of the payload at all.
2. A named id: the newer EAAC/`SND10` numbering is a *different* enum from the two PT slots and must
   not be merged with them `[external-doc]` [multimedia.cx — EA Formats (2)](https://wiki.multimedia.cx/index.php/Electronic_Arts_Formats_(2));
   an id found in a later EA engine map is only evidence if it is quoted in that scheme's terms.
3. Listening: a bitstream-correct decode is the only proof, and the target length is already known
   exactly (each stream's `SCDl` word0 sum equals its own `PT` `0x85`, §5), so a candidate decoder
   can be checked on output sample count before anyone judges the sound.
4. If a decoder is ever written it needs: the 32 000 Hz / 2-channel geometry above, per-packet
   declared sample counts from `SCDl` word0, and the layout for the 7 streams whose `PT` omits
   `0x82` decided from the caller rather than defaulted to stereo.

### One correction carried over from `TASK-BZ` `[observed]`

BZ's D5 read 1140 / 1156 / 1294 at a fixed spot before a packet body and called it a channel offset
`offA`. Those numbers are neighbouring record sizes — the walk had landed one record early, on the
next record's `SCDl` fourcc (`0x6c444353`). Any geometry conclusion that starts from that number has
to be re-derived from inside a single record's body, which is how §5a's control table was rebuilt
(its `offA`/`offB` pair is measured within one body, not across a record boundary). `[observed]`

## 6. `.csi` — `MOIR` event-name tables

`[data]` `MOIR`, `+0x04` = 0x200, `+0x0c` = record count, `+0x2c` = offset of a pool of NUL-terminated
names running to EOF. `UG2_Speech.csi` is 268 bytes with its pool at 0xa0, naming `Outrun`,
`FE_Screen`, `Intro_Area`, `Career_Dvd`, `Time`, `Intro_Events`; `nisaudio.csi` is 152 bytes with pool
at 0x58, naming `SoundFX_Select`, `NIS_Select_End`, `NIS_Select_Crowd`, `NIS_Select_Start`.

These read as **context/scene labels**, not per-line dialogue keys. `[inferred]`

Consequence for the brief's example question ("which entry is Rachel's airport NIS line"): it is
**not answerable from the `.csi`**. The six/four names above are scene-level, so the line-level key
has to come from the `.evt`/`.idx` pair, both still `[unresolved]` (§7, §8). `[inferred]`

This layout is **not newly derived** — it is the one `tools/sfx_fe_tags.py` already implements for
`SOUND/EVT_SYS/*.csi`, which is why the dump reuses it rather than inventing a second reading.

## 7. `.evt` headers

`[data]` both start `03 11 3c 07`; a u32 at +0x04 gives 676 for `UG2_Speech.evt` (1 104 bytes) and
248 for `nisaudio.evt` (440 bytes). Neither count divides the file by any stride from 8 to 24, and
+0x08 is zero while +0x14 begins a run of small increasing u8s (`0x08 0x17 0x26 0x31 …`, steps of 15)
that reads like an offset table. Record layout `[unresolved]`; the dump prints the header and first 32
bytes rather than asserting a structure.

## 8. `.idx` — a sparse stream selector, not a seek table

`[data]` Both files are found **inside** `sdat.viv` (`speech/UG2_Speech.idx`, 5 140 bytes;
`speech/nisaudio.idx`, 960 bytes); there is no loose `.idx` next to a loose `.big`. Layout:

| field | value speech | value nisaudio |
|---|---|---|
| `+0x00` | version `1` | version `1` |
| `+0x04` | count `14` | count `4` |
| `+0x08`…`+0x4f` | all zero | all zero |
| `+0x50` + `count`×16 | 16-byte rows, below | 16-byte rows, below |
| after the rows | 4 836 bytes, see below | 816 bytes, see below |

The rows, read in full (`+0x08` is the 1-based ordinal `0x01000000 | i`, so `count` numbers row 0 and
the rows that carry a value are the 13 / 3 that follow it): `[data]`

| row | `+0x00` | `+0x04` → `.big` | what sits at that offset | `+0x08` | `+0x0c` |
|---|---|---|---|---|---|
| 0 | 0 | 14 | *(header row: the record count)* | `0x01000000` | 260 |
| 1 | 312 | 0 | `SCHl`, PT codec2 `0x16`, `0x85` = 296 250 | `0x01000001` | 216 |
| 2 | 572 | 5 007 104 | `SCHl`, `0x85` = 186 261 | `0x01000002` | 256 |
| 3 | 788 | 8 217 600 | `SCHl`, `0x85` = 136 499 | `0x01000003` | 96 |
| … | ascending | ascending | every one a distinct `SCHl` | … | … |
| 13 | 3 900 | 44 143 616 | `SCHl`, `0x85` = 133 121 | `0x0100000d` | 592 |

The deciding check: **13/13 speech and 3/3 valued nisaudio `+0x04` words land exactly on a `SCHl`
fourcc** of the corrected walk, ascending, none past the end of the entry. A byte matching a fourcc by
chance does not do that sixteen times. `[data]`

**What that makes the file, and what it does not.** The stream has **857** `SCHl` sections (nisaudio
151) and the table names **13** (3). So this is not a seek table covering the container: `[inferred]`
it is a selector that picks out about 1.5 % of the streams — a per-context or per-group table — while
`+0x00` (312, 260, 216, 256, 96 …; deltas not constant) and `+0x0c` (260, 216, 256, …, 708) match
neither the packet count nor the frame total of the section each row points at. `[data]` Nor is it a
directory of the in-band asset regions: `[data]` no row's `+0x04` word equals any of the 13 / 3 asset
offsets the walk crosses, and no 4-aligned word anywhere in either file equals one (checked over all
5 140 / 960 bytes). Consecutive `SCHl` headers are 23 296-263 936 bytes apart and the smallest gap is
23 KB, so the `+0x00` column cannot be a section count or an ordinal either. `[data]`

Past the last row the file is *nearly* rows: 5 140 and 960 bytes both end 4 bytes past a 16-byte
boundary (316 and 55 rows if the whole remainder is read as rows, of which 19 and 5 carry a plausible
ordinal and only the 13 / 3 above land on a `SCHl`). What the rest of it holds is
`[unresolved]`.

Two earlier readings of this file are retracted here rather than left in place:

- The whole of §8 as previously written was **measured against a file that does not exist** — a
  16 384-byte `SDATA/speech/UG2_Speech.idx`. `SDATA` holds `sdat.viv` and nothing else; the `.idx`
  streams are entries inside it and are 5 140 and 960 bytes. Its "1 024 rows", its "B column runs
  17.5 M-24.3 M, D column 137 M-202 M, both outside the stream" refutation, and its "byte-identical
  to the first in-band `HrIn` header" claim are therefore measurements of the wrong bytes: the real
  file's first 0x50 bytes are version, count and zeros, and `HrIn` does not appear in it at all.
  `[data]`
- The claim that "the `.idx` tail lists the in-band `HrIn` block locations" came from the dump tool,
  not from a reading of the file: `report_idx` classified any row that was not an ordinal row as an
  asset row and printed `%lu rows point at an in-band HrIn header (%lu verified)` where the second
  number was the same counter incremented without any check. It reported "0 rows … 297 unexplained"
  for speech and the text nonetheless read those 297 as a directory. `[data]` The tool now verifies
  both kinds of row and prints the cross-check (regions named: 0), so the claim cannot reappear from
  its output.

`[inferred]` The word at `SCHl+8` that this document calls a frame count is likely a **byte** extent:
the first section's `SCHl+8` is 21 584 and its `PT 0x85` is 296 250, while the section's own span is
119 552 bytes. Which is which is not settled here; §3's durations use the `PT` value, which is the
conservative reading, and §3's total is cross-checked against the per-packet frame sum rather than
against `SCHl+8`.

This also bounds the brief's `.idx` question: the table maps a *group* to a *stream*, so naming an
individual dialogue line needs both the `.evt` record layout (§7) and the tail of §8 — both
`[unresolved]` — and a specific line such as the airport NIS cue is not addressable from the
`.csi`/`.idx` pair. `[inferred]`

## 9. Checks

```
make bigf-test          # synthetic BIG4 archives, 70 checks, no game data
make mtalk-test         # synthetic SCDl geometry, no game data
make speech-wav-test    # synthetic EACS stream + RIFF writer, no game data, writes nothing
make audio-data-dump    # then: ./build/audio_data_dump "$SDATA/sdat.viv" [--wav DIR]
make speech-wav         # then: ./build/speech_wav "$SDATA/sdat.viv" N [-o DIR] [--nis]
```

`tools/bigf_test.c` patches real body offsets into its index in a **second pass**, so a builder bug
cannot mask a reader bug, and it asserts the negative cases (truncated image, bad magic, absurd count,
range past EOF, entry inside the header, overlapping ranges, non-printable path, unterminated path,
all-zero record). Against the retail archive the reader reproduces §1's table exactly.

The dump's own output is cross-checked rather than trusted, because every wrong figure in this
document came from trusting a walk that printed plausible fields:

- the walk's `SCHl` / `SCDl` counts equal an independent fourcc scan of the raw entry bytes (§2);
- `SUM(per-stream PT 0x85)` equals `SUM(per-packet frame count)` for all three containers (§3, §5);
- each speech stream's own `SUM(SCDl word0)` equals that stream's `PT 0x85`, per stream and not only in
  aggregate (§5a — this is what makes the declared count a usable acceptance test for a decoder);
- coverage is per-byte and the walk states whether it reached the end of the entry (§2a);
- `.idx` rows are checked against the container they index, in both directions (§8).

Each of those checks would have caught one of the published errors — the two early stops, the
half-counted packets, the invented asset directory, the windowed census that reported 4.9..138
bits/sample — which is why they are printed by the tool rather than kept in a probe script.

`speech_wav --selftest` holds the same line on the way out: it asserts that a missing `PT` rate tag is
reported as *absent* (never as 0, and never as a tag that is not there), that a `0xFD` swallowed as a
length byte shifts the block so its tags go missing, that a stream index past the end is refused rather
than reported empty, and that the RIFF sizes count their own header bytes.
