# Gate speed (task GS) - status: pass 2 done; 2-slot test and full gate not run

## Done
- Builds off the lock: tools/gate_run.py `heavy_prefix(locked=False)`; make steps and `make ...` cmd steps run under
  `nice -n 15`, `-j` capped at 2, no flock. Only game steps (and non-make cmd steps) take the lock.
- Fast mode: `--uncapped` or `OPENUG2_UNCAPPED=1` (src/main.c, vsync flag at the device create, and the
  `--resident-realtime` pacing). `gate_run.py --fast` sets it for game steps. Default behaviour unchanged.
- `gate_run.py --jobs N` (default 1): consecutive game steps run on N threads, each holding a non-blocking flock on
  `<lock>` or `<lock>.k`; start-up is serialised with a memory check. Untested on real games (RAM was too tight).

## Findings (pass 2, lock-held runs via OPENUG2_HEAVY_LOCK, bare)
- Renderer: V3D 7.1.10.2, Mesa 25.0.7 (hardware, not llvpipe); now logged at startup ("gl: renderer=...", src/rhi_gl.c).
- The earlier 3.6 fps (s6c 112 s) was CPU contention from other agents (load 14), plus step timeouts that
  counted lock-queue time. Uncontended: s6c 400 frames 35.5 s, s7 5600 frames 378 s (~15 fps), p3-desktop 21 s.
- Fast mode gives no speedup on script steps: s6c 35.5 -> 35.8 s, s7 377.8 -> 385.1 s, p3-desktop 21.4 -> 21.2 s.
  There is no limiter on those steps; they are GPU/CPU-render bound.
- Sampling (gdb, no perf installed): main thread time is in Mesa/drm ioctl waits during frames and in
  n2_tpk_open/world load during the 6 s load. No single game hot spot.
- Skipping or shrinking draws on non-screenshot frames is NOT provably logic-neutral: draw calls interleave with
  streaming/resident uploads, HUD layout and g_dbg counters, and the only readback is capture (render.c:736). Not done.
- Equivalence capped vs fast: spec rules identical PASS (s6c 6/6, s7 11/11, p3-desktop 5/5). s6c: log identical,
  screenshot identical. s7 and p3-desktop: screenshots differ in a few percent of pixels, but a capped-vs-capped
  control shows the same (s7_sponsor (was s7_end) 1.89% both, p3 2.5% both, same images identical), so that is run-to-run noise
  (wall-time loading pumps, resident prepare counters), not fast mode.
- gate_run: lock default `.heavy.lock` in the directory that holds the checkout (--no-lock to opt out); game steps hold the lock in
  the runner so the step timeout starts after the lock is acquired.
