# M3-P1: VP6 decoder + EA movie reader (standalone library)

Files: `src/ea_movie.[ch]` (container), `src/vp6.[ch]` (decoder), `tools/vp6_test.c` (test tool),
Makefile targets `build/vp6_test`, `vp6-test` (container scan of `$(VP6_MOVIES)`, default `$(OPENUG2_DATA)/MOVIES`).
No game data is stored in the repository.

## Sources (public)
- On2 "VP6 Bitstream & Decoder Specification" v1.02: http://multimedia.cx/mirror/vp6_format.pdf  (primary source)
- EA movie chunks (MVhd/MV0K/MV0F, 32-bit LE sizes incl. 8-byte header): https://wiki.multimedia.cx/index.php/Electronic_Arts_VP6
- VP6 overview: https://wiki.multimedia.cx/index.php/On2_VP6
- /usr/bin/ffmpeg used only as a black-box oracle (decode to yuv, compare; crafted test streams made with an own bool encoder). No ffmpeg source read or copied.

## Results (this commit)
| item | status |
|---|---|
| ea_movie: all 32 files parse, frame count == MVhd, sane sizes | PASS (`vp6_test scan`) |
| intra frames (bool and huffman partitions) | PASS, bit exact (99 dB) vs ffmpeg: ealogo_en, FMVOpening, Scene01_en frame 0; blank.vp6 all 25 frames exact |
| inter frames | MOSTLY: first 300 frames avg Y 91 / 86 / 96 dB (ealogo_en 80 fr, FMVOpening, Scene01_en); bit exact until a frame carries a mode-probability delta update (see gaps) |
| all movies decode all frames without crash/error | PASS (container+decoder run clean, picture content after the first inter frame is wrong) |
| speed (Pi 5, -O2, 1 thread, 512x512, whole file) | 357 fps Scene01_en, 373 fps FMVOpening |
| EA ADPCM R3 audio (stretch) | not started |

## Where the spec is wrong / incomplete (found with the oracle)
1. Bool coder: `Split = 1 + (((Range-1)*Prob) >> 8)` (spec text says >>7, impossible).
2. Intra frames: a probability that is not updated takes the last updated value *of the same node index* seen earlier in the
   scan of contexts (starts at 128) instead of a flat 128. DC loop and AC loop share that running table.
3. Chroma DC predictor for intra blocks starts at 128 (luma 0); inter references start at 0.
4. DC prediction with both neighbours: `(L+A)/2` truncated toward zero (no sign term).
5. Huffman trees: weights from the bool tree (root 256, left=w*p>>8, right=w*(255-p)>>8, min 1); equal weights: higher token
   index sorts first, a merged node goes before nodes of equal weight. Verified by exhaustive prefix tests.
6. Frame header: MB counts (not 8x8 fragments) in the intra header; bool decoder starts after the 2-byte Buff2Offset.
7. EA frames are stored bottom-up (the tool flips when dumping/comparing).
8. Mode probability table: the (even,odd) pair order is (not-same, same) and the three rows are used as
   neither-neighbour -> row 1, nearest-only -> row 2, both -> row 0 (fits blank.vp6; flat-MV streams then consume the partition exactly).
9. Chroma/luma IDCT: spec IDCT with +8 rounding before the final >>4 reproduces ffmpeg for DC-only blocks.

10. Inter: the MV sign bit exists only for non-zero components; VQ mode vectors (B(174)) are pair-swapped relative to the baseline
    table; mode-probability delta section has TEN sets (not 20). All verified with crafted 4x4-MB streams vs ffmpeg
    (modes NO_MV/INTRA with baseline and VQ rows, PLUS_MV full-pel vectors incl. zero components: exact).

## Gaps / evidence for the next pass
- Mode-probability delta updates: which xmit entries a set adjusts is NOT identified. Frames carrying them desync partition 1
  (`boolcoder.over` > 0): ealogo_en frame 72 (section k=1: sets i=1 -4, i=4 -16, i=5 -16, i=6 -16, row before
  `22 187 1 1 17 0 0 0 0 0 6 3 4 0 1 0 4 4 1 0`), FMVOpening frame 257 (k=1: set 0, -16, row `8 229 ...`), later frames follow by drift
  (golden/prev reference damaged). Currently each set adjusts both entries of mode pair i (fewest failing frames of the mappings tried:
  set->entry i / i+10 / 2i / 2i+1 / both, sign flipped; hypotheses exhausted). Crafted single-delta streams (k=1, entry 0, +8, entry
  index 0..19, both signs, scale .5/1/2/3) never reproduced ffmpeg's decode, so the delta is probably not a plain add on one entry
  (maybe applied to the derived probabilities or magnitudes differ); the delta tree decode itself (171/83/199/140/125/104 + 7 bits) is unverified.
- Fractional MVs, 4MV chroma rounding and golden refresh are exercised by the passing real frames (4MV/golden MBs occur in them) but were not isolated.
- Advanced profile (loop filter, bicubic) parsed, loop filter not implemented; retail movies are all version 7 simple profile.
- EA ADPCM R3 audio decoder not started.
