# Gate speed (task GS) - status: steps 1 and 3 and the 2-slot code done; steps 2/4/5/6 measurements NOT finished

## Done
- Builds off the lock: tools/gate_run.py `heavy_prefix(locked=False)`; make steps and `make ...` cmd steps run under
  `nice -n 15`, `-j` capped at 2, no flock. Only game steps (and non-make cmd steps) take the lock.
- Fast mode: `--uncapped` or `OPENUG2_UNCAPPED=1` (src/main.c, vsync flag at the device create, and the
  `--resident-realtime` pacing). `gate_run.py --fast` sets it for game steps. Default behaviour unchanged.
- `gate_run.py --jobs N` (default 1): consecutive game steps run on N threads, each holding a non-blocking flock on
  `<lock>` or `<lock>.k`; start-up is serialised with a memory check. Untested on real games (RAM was too tight).

## Findings so far
- Only frame-pacing code in the game: vsync (off already for --shot / ai-drive-audit) and the 60 Hz sleep that exists
  only for `--resident-drive-audit/--ai-drive-audit --resident-realtime`. Gate script steps (--input-script) run one
  fixed sim step per frame (`deterministic_sim`), with no limiter. So the expected gain from --uncapped on script steps
  is small; s6c (400 frames) took 112 s capped, about 3.6 frames/s including ~5.6 s load: the cost looks CPU-bound
  rendering on the software GL path, not sleeping. Not yet confirmed by an uncapped run.
- Wall-clock UI timers (SDL_GetTicks: shop loading 1200 ms, outrun notices, loading pump) are NOT simulated time; a
  faster run could change when those fire relative to frames. Equivalence must be checked per step before use.

## Proposed RULES-COMMON text
- Builds (`make`) run unlocked: `nice -n 15 make -j2 <target>`. No flock for builds.
- Only game runs take the lock: `flock /home/nike/openug2-dev/.heavy.lock nice -n 10 <game cmd>`; one game at a time.
  gate_run.py takes the lock itself for game steps; run it bare with OPENUG2_HEAVY_LOCK set, never inside flock.
- Check >= 2500 MB available before a game run.

## Open
Capped vs fast comparison (s6c, s7, p3-desktop), 2-slot RAM test, full gate timing. Runs were aborted at the
orchestrator's request because available RAM fell to ~460 MB with several agents' games running. My measure script
wrongly wrapped runs in an outer flock; use `OPENUG2_HEAVY_LOCK=... python3 -I tools/gate_run.py ... --fast` instead.
