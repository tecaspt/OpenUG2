# Second retail capture (max settings, 640x480, lead, 2026-12-14)

Source: owner apitrace capture with every graphics option at maximum. Indexed once with
re-tools/trace/index.py -> idx2/ (per-frame gzip JSONL); query with re-tools/trace/q.py.

Frame 2600 (driving, world headlight active) render-target sequence:
1. RT 2022752: world (e41a79a8 x115) + car (c9c0ae44 x11), then 4-tap blur 5493f31c: a road-reflection
   pre-pass (scene rendered for the road mirror, then blurred).
2. Six RTs (2108448, 2071232, 2032512, 2068640, 2016544, 2069856): world only, 10-65 draws each: the
   six faces of the car environment cube (car reflections ON in this capture).
3. Back buffer 1324448: world 225, world headlight c72ddf95 197, and two new road shaders:
   - adbbd645 (VS f18a832e): out.rgb = 2*t0*v0 + t1*v0.a style blend with t1 = reflection target 2218624.
   - a4393c19 (VS 6677a798): world headlight variant with an extra reflection texture on stage 3.
   Then car c9c0ae44 x107.
4. Post chain on the back buffer: 4-tap blurs 5493f31c (weights c0..c3 = 1/3, 1/6, 1/3, 1/6) between
   RTs 1434688/2108576/2068448/2022624, and single full-screen draws with PS 1ece6f68, 260edbc0,
   d6a4969a, 726855cf, ce9b1bbf: the visual-treatment / bloom chain.

Consequences:
- The first capture (no filter pass, no car reflections) reflected lowered settings; at maximum, retail
  DOES run a post-process chain and car reflections, and renders a road reflection layer. The screen
  tint default (off, commit on claude/visual) must be revisited against this chain.
- Next: decode the post chain shaders and constants; decode the road reflection pass and our equivalent.
