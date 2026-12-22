# Style popups: POWER SLIDE / NEAR MISS

Addresses are retail speed2.exe virtual addresses. Source: exe RE, no code copied.

## Power slide (detector 0x56f4c0, timed update 0x56e920, row 34 in GLOBALB)
- Slip b = forward speed >= 1.0 ? |heading - velocity direction| wrapped to +-pi : 0 (0x59fa10 / 0x591d90).
- Gate (all): b > 5 deg (0.0872665 rad); 3D speed |v| > 17.88109 m/s (0x79db38); 4 wheels grounded; no veto.
- f = min(1, |v|*b/20) (0x79db3c).
- Crash cancel: player collision impulse > 5.0 within the last 0.1 s. State 1 goes idle; state 0 goes to state 4 (CRASH), no banking.
- Each gated frame: f set, last = now; if idle: state 1, start = now, score = raw = 0.
- since = now - last. If since > 0.3: state 0 -> state 3 (BANK (int)score); state 1 -> idle.
- States 0/1 and since < 2*dt: score += 120*f*dt, raw += 120*f*dt.
- State 1, now - start > 0.1 and raw >= 50: state 0 (SHOW). In state 0 UPDATE shows (int)score as "+%d".
- States 3 and 4 return to idle on the next tick. No cooldown.
- Port: `hud_powerslide_step` (src/hud_race.c). Port enum: IDLE, BUILD(1), SHOW(0), BANK(3), CRASH(4).
  Crash input holds for 0.1 s after the impulse; a crash frame skips the gate.

## Near miss (0x56f170)
- Precondition: player speed > 13.410818 m/s and no contact in the last 0.2 s.
- Enter when gap < 1.5 and |v_player - v_other| > 35.76218 m/s. Port gap = OBB support-radius gap proxy (main.c).
- Award when gap > 1.875 with no contact; cancel on contact.
- Score 100. Multiplier +1 after each award (max 5); resets to 1 only on a player collision.
- Display "+%dx%d" (100, mult) when mult > 1, else "+100".

## Presentation (HUD_SingleRace.fng)
- Caption justification 6 = right + vertical centre; the bit of value 4 gives anchor_y = -0.5*line*size_y
  (`ha_text_anchor_y`, src/hud_asset.c). Expected caption 'P' top at FE y -14.4, score '1' top at +6.1.
  The unit test uses synthetic metrics (no retail font in the tree); verify against the real font in-engine.
- Lifecycle, explicit phase per popup: SHOW starts animate (600 ms) then holds the authored base scale (0.9);
  BANK starts fadeout (900 ms); instant rows (near miss) start fadeout on the frame after they appear;
  CRASH switches colour and hides 1.0 s after the last update.
- Port crash colour (230,40,40) is a placeholder; the retail colour is not yet derived.
