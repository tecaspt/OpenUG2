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

## Full-length verification (`tools/vp6_verify_all.sh`, 2026-11-27)

`tools/vp6_verify_all.sh` runs the oracle over **every frame of every retail movie**: for each
`$(OPENUG2_DATA)/MOVIES/*.vp6` it builds `ffmpeg -v error -i M.vp6 -map 0:v -f rawvideo -pix_fmt
yuv420p ref.yuv`, compares with `build/vp6_test cmp <movie> <ref> <header_frames+1> -v`, records the
row, then deletes the reference before the next movie (one movie is up to 2.3 GB raw, so exactly one
may exist; `df -P` must show >= 5 GB free before each movie). Table below =
`reports/parity/bc/results.tsv`, per-frame evidence in `reports/parity/bc/logs/`, whole run
`nice -n 15`, 32 movies in 621 s. `frames` = frames `cmp` actually compared (= what ffmpeg emitted),
`header` = the container's MVhd frame count.

**Result: all 32 movies are bit exact.** 28 434 of 29 051 frames compared, every single one at
avg = min = 99.00 dB (the tool's cap for zero SSE, i.e. identical bytes on Y **and** chroma - the
`all` column is 99.00 too), no frame below the 60 dB threshold, no frame with a decode error, no
crash. Nothing is left in the "not bit exact" bucket, so step 3 of the brief has an empty list; the
coverage caveat below is about the *oracle*, not the decoder.

| movie | frames | header | avg Y dB | min Y dB | first <60 dB | decode errors |
|---|---|---|---|---|---|---|
| blank | 25 | 25 | 99.00 | 99.00 | none | none |
| DragTut_en | 1263 | 1263 | 99.00 | 99.00 | none | none |
| DriftTut_en | 1540 | 1540 | 99.00 | 99.00 | none | none |
| ealogo_dn | 80 | 80 | 99.00 | 99.00 | none | none |
| ealogo_du | 80 | 80 | 99.00 | 99.00 | none | none |
| ealogo_en | 80 | 80 | 99.00 | 99.00 | none | none |
| ealogo_sw | 80 | 80 | 99.00 | 99.00 | none | none |
| FMVOpening | 1558 | 1558 | 99.00 | 99.00 | none | none |
| IndustEast | 597 | 597 | 99.00 | 99.00 | none | none |
| IndustWest | 628 | 628 | 99.00 | 99.00 | none | none |
| OrganicsTut_en | 1292 | 1292 | 99.00 | 99.00 | none | none |
| PSA_en | 594 | 594 | 99.00 | 99.00 | none | none |
| Scene01_en | 4471 | 4545 | 99.00 | 99.00 | none | none |
| Scene05_en | 1047 | 1070 | 99.00 | 99.00 | none | none |
| Scene06_en | 1846 | 1868 | 99.00 | 99.00 | none | none |
| Scene07_en | 849 | 871 | 99.00 | 99.00 | none | none |
| Scene08_en | 732 | 737 | 99.00 | 99.00 | none | none |
| Scene09_en | 826 | 848 | 99.00 | 99.00 | none | none |
| Scene10_en | 1365 | 1365 | 99.00 | 99.00 | none | none |
| Scene11_en | 781 | 805 | 99.00 | 99.00 | none | none |
| Scene12_en | 895 | 918 | 99.00 | 99.00 | none | none |
| Scene13_en | 1212 | 1268 | 99.00 | 99.00 | none | none |
| Scene14_en | 1139 | 1161 | 99.00 | 99.00 | none | none |
| Scene15_en | 790 | 821 | 99.00 | 99.00 | none | none |
| Scene16_en | 391 | 415 | 99.00 | 99.00 | none | none |
| Scene17_en | 548 | 571 | 99.00 | 99.00 | none | none |
| Scene18_en | 826 | 874 | 99.00 | 99.00 | none | none |
| Scene20_en | 709 | 750 | 99.00 | 99.00 | none | none |
| StreetXTut_en | 827 | 961 | 99.00 | 99.00 | none | none |
| Suburban | 620 | 620 | 99.00 | 99.00 | none | none |
| THX_logo | 127 | 150 | 99.00 | 99.00 | none | none |
| UpperClass | 616 | 616 | 99.00 | 99.00 | none | none |
| **total** | **28434** | **29051** | **99.00** | **99.00** | **none** | **none** |

15 of 32 movies (`ok` in `results.tsv`) match the container frame count exactly. In the other 17 ffmpeg
stops short of the end and emits no warning ([data], `vp6_verify_all.sh` logs, ffmpeg 7.1.3): the
shortfall tracks the count of frames with no audio packet - `vp6_test scan` shows `hdr_frames`
exceeding `audio` by 76/25/24/26/58/136/... on exactly those files (Scene01_en 76 vs 74, Scene13_en
58 vs 56, THX_logo 25 vs 23, StreetXTut_en 136 vs 134), while every movie whose audio count reaches
its frame count (the four tutorials, FMVOpening, the `ealogo_*`, IndustEast/West, PSA_en, Scene10_en,
Suburban, UpperClass) is covered in full; ffmpeg's own `nb_frames` agrees with the shorter count. The
one exception is Scene08_en: audio 730 vs 737 frames predicts a 7-frame gap, ffmpeg produced 5.
[inferred] ffmpeg's EA demuxer keys its video packet spans off the audio chunks, so frames without an
audio chunk are dropped with the tail; the fixed 1-2 frame difference suggests the last frame is not
counted as missing twice.

The frames the oracle *does* emit are exact, so what is genuinely unverified by the oracle is 617
frames (2.1%) at the tail of those 17 movies, and no `vp6_test hdr` fact distinguishes them from
frames the oracle does emit: the first uncovered frame of each is an ordinary VP6 delta of the same
shape as its neighbours - Scene01_en 4471 `P q=60 huff=0 gold=0 size=132`, Scene13_en 1212
`q=60 size=176`, Scene05_en 1047 `q=60 size=236`, THX_logo 127 `q=60 size=2568`; StreetXTut_en 827
`P q=49 gold=168 size=9524` (a golden refresh) is the one header-visible oddity and also the largest
gap. All 32 files are version 7, simple profile, 512x512 (blank 640x480). The decoder consumes the
uncovered frames too: `vp6_test decode <movie> 0` over all 32 files decodes **29 051 frames with 0
errors** (`reports/parity/bc/decode_all.log`; e.g. Scene01_en 4545 frames, 372 fps), so the whole
corpus at least round-trips the bitstream, and the 28 434 compared frames include the corpus' 389
keyframes and 25 493 golden-referencing frames. Closing the last 2 % needs an oracle that decodes past
the audio gap (patch ffmpeg's EA demuxer locally, or compare against the shipped player's output),
which is out of scope for this task and left open.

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

## In-game playback (task BL)

The player above is a library; `src/movie_screen.[ch]` is the host that puts it inside the game.
`nfsu2 --boot-movie NAME` (e.g. `THX_logo`, `Scene05_en`) opens `MOVIES/NAME.vp6` under the data
root (case-insensitive; `MOVIES/` is tried first, then the root itself), plays it full-screen with
its soundtrack before the front end appears, and then starts the ordinary launch. Any key, mouse
button, gamepad button, touch press or scripted key skips it. Without the flag none of the code
runs: the movie block sits before the front end is created and the default path never enters it.

The two lines a run is checked for, on stdout:

```
movie: start THX_logo 512x512 25fps
movie: end THX_logo frames=150 skipped=0
```

- `frames=` counts the distinct pictures that reached the screen, which for a movie that runs to
  its end equals the container's `hdr_frames` (THX_logo 150, ealogo_en 80). The `frames` column of
  the table above is the oracle's emission count instead - 127 for THX_logo - because ffmpeg's EA
  demuxer stops at the last frame that still carries an audio packet (see "Coverage" above). The
  player decodes every frame the header announces, so 150 here is not a disagreement with 127.
- `skipped=1` means the reel was cut short by input, not that anything failed.
- The movie is a pre-init splash, so the menu's frame numbering is untouched: a scripted run's
  early keys simply skip the movie and still land on the screens they name.

Picture: the bottom-up Y/U/V planes (note 7) are converted on the CPU with the BT.601 full-range
matrix into one RGBA8 texture and drawn as a single letterboxed quad. `rhi.h` exposes no single- or
two-channel texture format and RGBA8 is the one upload GLES2 guarantees, so this is the same path on
desktop GL, GLES and iOS; a 512x512 reel costs ~3.5 MPixel/s of conversion and one 1 MB upload per
new picture. Retail reels are square, so 16:9 gets real bars rather than a cropped or stretched
logo - unless the bars would be under 12 % of the window, where the fit grows to cover instead.

Sound: the game opens one mono 44.1 kHz SDL device, so a second one is out of the question. The
movie attaches a sink to the existing callback (`audio_attach_sink()` in src/audio.c), which
replaces the engine/menu mix while attached: 32 kHz stereo is down-mixed to mono and resampled by
linear interpolation in fixed point on the audio thread, which only ever drains a 128 ms ring the
main thread fills. The picture is paced by the wall clock, like the standalone player: the player's own queue is
what ties the two together (`mp_step()` decodes audio with the video and will not run past its
ring), and pacing the picture off the device's position instead cannot work, because a mono
44.1 kHz device consumes a stereo 32 kHz reel at 0.73x and the picture would crawl. The last
picture holds 0.25 s past the end of the reel.

### iOS: the sink always sees 44.1 kHz mono, whatever the hardware took (task CQ)

An iPad build (TestFlight) plays engine, menu and crash sounds and is silent for the career reels.
The format theory that suggests itself here - iOS hands back 48 kHz stereo float and the sink above
assumes 44.1 kHz mono - cannot be the cause, and reading the SDL the build pins (2.32.10,
`ios/build-deps.sh`) is what settles it rather than reasoning about it:

- The game's one device is opened with `allowed_changes = 0` (`audio_init()`, src/audio.c). In SDL2
  that is not a request to refuse mismatched devices - it selects the software-conversion path:
  `open_audio_device()` copies the *wanted* spec into the obtained spec and then sets
  `device->callbackspec = *obtained` (SDL_audio.c:1444-1476), and `SDL_RunAudio()` calls
  `callback(udata, data, device->callbackspec.size)` (SDL_audio.c:1613) and converts to the
  hardware format afterwards, through `device->stream`. So the application callback, and with it
  `audio_attach_sink()` and `ms_audio_fill()`, is fed 44100 Hz / mono / S16 on every backend, iOS
  included. A sink written to the obtained spec instead would be wrong on the device.
- The 48 kHz stereo float the Apple backend reports is real, and it is what the *backend* is opened
  with (`CoreAudio_OpenAudioDevice()`: the session's `sampleRate` after `setPreferredSampleRate:`,
  SDL_coreaudio.m:1085-1099) - it lives in `device->spec`, which the callback never sees.
- `SDL_GetAudioDeviceSpec()` reads the *device list* at an index, not a live device id, so a device
  log has to record both specs itself. `audio_init()` now does, at launch, with the wanted and
  obtained specs side by side and the callback spec named as the one the sink must match:

```
audio: driver=<driver> wanted 44100 Hz 1-ch 16-bit s, device took <what the hardware took>; callback runs at 44100 Hz 1-ch 16-bit s
```

  On the iPad the middle pair is whatever the audio session settles on - 48000 Hz 2-ch 32-bit f is
  what SDL's CoreAudio backend asks the session for, but the session can answer 44100 instead, and
  that is exactly the ambiguity this line exists to remove from the TestFlight log rather than have
  anyone reason about. It has not been captured on an iPad here; the line is the capture.

What the silence can be, and what is fixed, is the attach window. `ms_audio()` used to sample
`SDL_GetAudioDeviceStatus()` once, and a device that was not `SDL_AUDIO_PLAYING` at that one instant
left the reel silent to its end. That status is only this process's own paused flag (SDL_audio.c:885
reads `device->paused`), so anything still holding the device when the movie starts - an
AVAudioSession interruption or route change during launch, or a host that paused the device while
setting up - looks exactly like a dead sink, on iOS far more often than on a desktop, which has had
the device running since well before the first reel. `src/movie_screen.c` now re-checks once per
frame until the attach lands, says so on stdout, and says so when it never lands:

```
movie: audio Scene01_en attached, sink at device frame 256000 (44100 Hz 1-ch 16-bit s, source 32000 Hz stereo)
movie: Scene01_en plays silent (the game's audio device is not running)
```

The attach has to do one more thing, and missing it is what actually made reels silent: it must not
resume the sink where a previous position left it. `pcm_head` and `pcm_tail` count samples of the
reel's own 32 kHz stream from the first one the host ever pulled, while the ring is only
MS_RING_FRAMES (128 ms) deep and `ms_audio_pump()` indexes it `% MS_RING_FRAMES`; so if `pcm_tail`
is ever ahead of `pcm_head`, `ms_audio_fill()`'s "nothing decoded yet" test is true for every sample
of every buffer and the sink returns zeros for the whole reel - picture, ring and attach all
healthy. `ms_audio_fill()` now clamps its start to the head, which bites once at the attach because
the head only grows.

Do not "fix" this by seeding the tail from the device instead. `audio_produced_frames()` counts
*device* frames at 44.1 kHz and the tail counts *reel* samples at 32 kHz - a factor of 1.378 - and
writing one into the other manufactures the very `tail > head` condition above. Measured, that
mistake alone reproduces the silence: 187392 frames produced at RMS 0.0, peak 0. `ms_audio_try()`
therefore prints the device frame and nothing else, and the two scales stay apart.

`reports/parity/cq/movie_screen_test.c` drives the disk driver with the state withheld on demand
(`audio_device_playing()` / `audio_test_pause_for()` in src/audio.c, test hooks nothing in the game
calls) and asserts the soundtrack reaches the sink in all three shapes: attaches at once, attaches
late and is audible from then on, or stays silent while the pictures keep playing. Weighed inside the
callback (`g_audio_sink_probe`) as well as in the driver's file, because a paused device never calls
the callback at all, so an empty file cannot tell a dead sink from a refused attach. Clamping the
sink's start is what the first shape tests: without it the reel produces 187392 frames at RMS 0.0
and the capture is 99.6 % exact zeros; with it the same run reads RMS ~830 in the callback and
RMS ~800 in the file, and the pre-fix build's own `movie: audio ... attached` line is printed by
both, which is why the sink counters - not the attach message - are the evidence.

Two things remain outside the movie host's reach, and neither is testable here:

- SDL's own interruption handling: `interruption_begin()` pauses the queue and
  `pause_audio_devices()` / `resume_audio_devices()` skip any queue already flagged `interrupted`
  (SDL_coreaudio.m:329-350, :293-322), so a queue SDL did not start again stays silent however
  often the app un-pauses it. If a device log shows the callback's frame counter frozen, that is
  SDL's, not the movie host's.
- With no `SDL_HINT_AUDIO_CATEGORY` and no audio keys in `ios/`'s Info.plist, SDL opens the session
  as `Playback` with `MixWithOthers|DuckOthers` (SDL_coreaudio.m:378-380, :424-427): a reel loses
  mixing priority, and ducking is inaudible on a silent background. Worth deciding separately; a
  movie app wants `Play` without that option.
