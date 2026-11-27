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
| inter frames | PASS: first 300 frames bit exact (99 dB, Y and chroma) on ealogo_en (80 fr), FMVOpening, Scene01_en |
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

11. Mode-probability delta section (spec section 10, Table 9 / Figure 9, pp. 30-35): 20 sets per context (the "Ten Sets" in Table 9 is
    wrong); per set B(205) flag, sign B(128) (1 = negative), magnitude tree. The tree in the pseudo-code has the first two decisions
    inverted: B(171)=0 -> small {B(83)=0: 8, B(83)=1: 4}; B(171)=1 -> B(199)=0 -> chain (B(140)=1:12, B(125)=1:16, B(104)=1:20 else 24),
    B(199)=1 -> 7 bits * 4. Set i adjusts xmit entry i^1 (internal order is the swapped baseline order); clamp 0..255.
    Found by crafted streams: a delta placed in an unused context (section 0) followed by a VQ section isolates the consumed bit count;
    a single delta in the used context sweeps the target entry/scale.

## Audio (task BB)
Files: `src/ea_adpcm.[ch]` (R3 packet decoder), `tools/ea_adpcm_test.c`
(`decode <movie.vp6> <out.raw>` / `cmp <movie.vp6> <ref.raw>`), Makefile target
`build/ea_adpcm_test` (compile) and `ea-adpcm-test` (decode every `$(VP6_MOVIES)/*.vp6`).
`ea_movie_next` (EA_PKT_AUDIO_DATA) hands us the SCDl payloads.

Sources for the format facts (facts extracted, then implemented from these notes; no code
copied — see the source rule in the task brief):
- Electronic Arts ADPCM (codec families incl. R3): https://wiki.multimedia.cx/index.php/Electronic_Arts_ADPCM
- EA / VP6 movie container audio chunks: https://wiki.multimedia.cx/index.php/Electronic_Arts_VP6
- /usr/bin/ffmpeg used ONLY as a black-box oracle (decode to raw PCM and compare; the
  installed ffmpeg carries the `adpcm_ea_r3` decoder). No FFmpeg source read or pasted.
  Public framing/tables reference for the facts below:
  https://github.com/FFmpeg/FFmpeg/blob/master/libavcodec/adpcm.c

SCDl packet layout (all big-endian), reverse-engineered against the oracle, byte-for-byte
on ealogo_en / FMVOpening / Scene01_en (32 kHz stereo, the only audio present in retail):
- `[0:4] n`    samples-per-channel the packet codes; the decoder emits floor(n/28) whole
  blocks = `n - n%28` samples per channel (ffmpeg's own count is the rounded one; the
  oracle totals match).
- `[4:8] offA` left-channel block-stream offset, relative to byte 12.
- `[8:12] offB` right-channel block-stream offset, relative to byte 12.
- the two channel block streams start at `12+offA` / `12+offB`. (Cross-check: ealogo_en's
  left stream is 3 raw + 43 normal blocks = 3*61 + 43*15 = 828 bytes = offB exactly.)

Per-channel block stream (repeats until floor(n/28) blocks are produced):
- control `0xEE` — RAW block: 4 bytes (BE s16 cur, BE s16 prev; seeds the predictor) then
  28 BE s16 literals (56 bytes). 61 bytes total, 28 samples.
- control `c` — normal block, 15 bytes: coeff1 = T[c>>4], coeff2 = T[(c>>4)+4],
  shift = 20 - (c & 0x0F); 14 data bytes carry 28 nibbles, each byte high nibble first
  then low nibble (the control byte's low nibble is the shift, not a sample).
- per nibble: acc = (int32)(sign_extend4(nib) << shift) + cur*coeff1 + prev*coeff2, summed
  in 32-bit two's complement; cur = clamp_s16(acc >> 8); prev = old cur. The pair (cur,prev)
  persists across packets (reset only at stream start via ea_adpcm_r3_reset).
- coefficient table T[20] = {0,240,460,392, 0,0,-208,-220, 0,1,3,4,7,8,10,11, 0,-1,-3,-4}.

Results: `cmp` is byte-identical to the oracle on ealogo_en (101416 samples/ch),
FMVOpening (2003484) and Scene01_en (5720260); all 32 movies decode with no error
(blank.vp6 carries no audio stream -> empty output). Decode speed ~50-60 M samples/s/ch.

## Gaps
- Loop filter / bicubic (advanced profile) not implemented; retail movies are all version 7 simple profile.
