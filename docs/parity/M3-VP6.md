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
| inter frames | NOT DONE: mode/MV parsing still desyncs on frames that use vectors/golden (see gaps) |
| all movies decode all frames without crash/error | PASS (container+decoder run clean, picture content after the first inter frame is wrong) |
| speed (Pi 5, -O2, 1 thread, 512x512) | 300+ fps on ealogo_en (includes wrong P frames; re-measure when inter is correct) |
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

## Gaps / next steps
- Inter frames: `src/vp6.c` parse_mb_pred / read_mv_comp. Diagnostic: with `-DDEBUG`-style `over` counter (bytes requested beyond
  partition 1, field `boolcoder.over`) a correct parse ends at ~0; frames using MVs still show hundreds. Suspects: motion vector
  decoding order/sign/long form, nearest/near selection (distinct vs not), 4MV chroma vector rounding, MV prediction base.
  Method that worked: craft 1x1-MB streams with a small python bool encoder and compare with ffmpeg (scripts were scratch, not committed).
- Advanced profile (loop filter, bicubic) is parsed but the loop filter is not implemented; all retail movies are version 7, simple profile.
- EA ADPCM R3 audio decoder.
