# Ordinary manual gears

Static inspection of PC 1.2 `speed2.nocd12.exe`, as in
`handoffs/LAN-SCREENS.md` (the handoff is in the parent workspace).
Addresses below are virtual addresses. The executable was read, never run.
`../re-tools/xref.py` was used for calls/references. `dis.py` could not import
`capstone`; bounded `objdump -D -Mintel --start-address=... --stop-address=...`
was used instead. No external material or runtime capture was used.

## Driver and option boundary

The driver vtable at `0x784fc8` has command/selection getters at +0x20/+0x24
(`0x405b20`, `0x405b30`), and setters at +0x28/+0x2c (`0x405b40`,
`0x405b50`). These read/write driver +0x1e4/+0x1e8. The mode setter at
+0x34 is `0x407280`. Mode 0 writes command -1; mode 2 also initially
writes -1. Modes 1 and 3 copy the current vehicle gear (+0x434) into the
command (`0x40728e–0x4072e7`). This distinction matters: -2 is a temporary
assisted selection, not the initial command of every nonzero driver mode.

Shift-up callback `0x407fc0` and down callback `0x4080b0` require a press
(nonzero byte argument). In **mode 2**, outside vehicle type 3, they produce
-2 (`0x408052–0x40805c`, `0x408126–0x408130`). The first press copies the
actual vehicle gear plus/minus one into driver +0x1e8, bounded to the top
on up, or first on down. Further presses while command is already -2
increment/decrement that selection (`0x40807e`, `0x408149`). Mode 1 instead
changes the direct command (`0x408010–0x408033`, `0x4080f7–0x408107`).
The callbacks are registered at `0x41e19f–0x41e220` (up actions 0x9b/0x9d,
down 0x9c/0x9e). These are driver modes, not profile byte values.

Profile transmission is at `0x83aa79 + 40*player`, 0 Auto / 1 Manual.
The labels and row are selected at `0x4b7636–0x4b7671` and
`0x4c3d87–0x4c3dfb`. At `0x5f17e3–0x5f17ef` that byte is copied unchanged
into the per-player configuration's +0x20. Setup passes its +0x20 byte to
the mode setter at `0x5f305f–0x5f3068`, `0x5faf67–0x5faf70`, and
`0x5f6e01–0x5f6e08`; there is also a conditional forced mode 1.
This establishes **Manual=1 takes the direct path**, whereas the observed
-2 producer is mode 2's shift override. It does not establish -2 as the
original menu Manual mode. Mode 2's upstream option producer is **not found**.
The pause toggle at `0x4c3cd2–0x4c3d1e` changes the profile byte immediately
and posts an event via `0x4c3d59–0x4c3d5f`; its complete delivery chain to
the mode setter is **not found**.

**Port:** profile Manual follows mode 1, the direct path. The up and down branches (`0x408010`, `0x4080f7`), the mode setter and the default gear
were read a second time. One press is one gear; nothing refuses a shift and nothing shifts by itself; down from first gives neutral; shift
presses are ignored while the command is reverse. Both local cars share the player[0] option and have their own button edges.
Mode 2 (-2, assisted) has no known option in this game; `drv_assist_*` stays unused.

## Initial and changing state

Driver creation `0x425fc0` sets mode 0 and command neutral (1) at
`0x426054–0x42605a`. Start-line hold writes neutral at `0x41e38f`; releasing
the hold calls the default-gear producer through `0x41043e–0x410440`.
That producer (`0x407310`) supplies first (2) for driver modes 1/3 and -1
otherwise. The gearbox's automatic selector writes its selected marker 1
at `0x5aa9a6`, and requests first from reverse/neutral at `0x5aa9af`.

Before the selector, `0x5abd3e–0x5abd5f` accepts driver selections only
in [2, top]. If the previous selected marker was 1, elapsed assist time is
cleared; otherwise it is retained. The selection is then copied to gearbox
+0x54. At `0x5aab76–0x5aabbc`, a changed selection remembers the current
gear in +0x40 and clears elapsed +0x50, including a refused downshift.
The refusal threshold is ratio[g]/ratio[g-1] * 1.2 * max RPM for g > 2;
above it both selection and target are restored to the current gear.
For first, the ceiling is idle+100 at throttle <0.2, otherwise zero.

**Port:** after a reset and at a start the selection is first (`0x407310`); switching the option while driving takes the car's gear (`0x4072b0`).
**[assumed]** in neutral that switch selects first, since nobody chose neutral. Elapsed time and remembered gear belong to mode 2 only.

## Mode 2 only: report automatic and later presses (not used by the port)

`0x5aaaf8–0x5aab0e` adds frame time even while the clutch is not locked.
Decisions then require locked clutch. When selected equals target, elapsed
strictly greater than 10 seconds returns -1 (`0x5aac03–0x5aac12`), as does
RPM strictly above max-300 when current gear exceeds remembered gear
(`0x5aac14–0x5aac39`). Below idle+100 in a gear above first, it requests
one downshift and returns -1 (`0x5aabcd–0x5aabfe`).

The caller `0x5abda9–0x5abdb9` gets the driver command, calls selector
`0x5aa960`, then writes the **returned command** back through the setter.
Thus the next frame uses -1, rather than invoking -2 again. There is no
fixed fallback duration in this chain: it stays automatic until another
producer changes the command. A later mode-2 shift press re-enters -2 from
the then-current gear, and the automatic marker makes the assist timer reset
on that selection.

## Reverse, neutral, integration and checks

The ordinary pedal-direction path writes direct reverse 0 at
`0x407cbe–0x407cc8`. Returning to forward throttle with that command calls
the default-gear producer at `0x407e4e–0x407e5c`. Neutral is also explicitly
forced by the start hold above. 
**Port:** the brake pedal at rest gives reverse as before; the throttle after reverse selects first.

## Open
- Drift events retain their legacy model by default. With `--drift-drivetrain`, Manual uses the shared gearbox there; see [DRIFT-DRIVE.md](DRIFT-DRIVE.md). Drag has its own gearbox. AI is unaffected.
- The delivery from the pause toggle to the mode setter was not traced; the port samples the option every frame.
- Seen in the game with `--dev-manual` (free roam): 1-2-3-1-N-1. Not compared with a recording of the original.

Tests: `drive-stage1-test`, `drive-stage5-test` (manual with contacts and dynamic body; automatic output identical to before),
`touch-controls-test` (shift buttons shown with Manual).
