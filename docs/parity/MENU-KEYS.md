# TRAX reorder and options exit inputs

Static research against the installed PC 1.2 executable; the game was not started.
Addresses below are executable virtual addresses unless identified as bundle offsets.
The audit's last traces for rows 3 and 10 and REPLAY's input notes were the starting
points. This records behaviour and evidence, without reproducing code or tables.
`[inferred]` marks conclusions that join separate paths rather than a direct test or
an explicit instruction. No runtime appearance or device behaviour was verified.

## TRAX: grab, move, drop and leave

**C grabs the selected song; C again drops it.** The logical pad action is
`JOY_EVENT_FENG_BUTTON1`, delivered as `PAD_BUTTON1` (`0xc519bfc0`). The physical
key chain is keyboard source `0x23`, scan code `0x2e` at `0x7fd9c0`; the binding
at `0x7fddd0` selects it for event `0x20`; the bridge at `0x7f9350` names that
event `FEPad_Button1`. These are fixed physical-key defaults, not layout-dependent
character guarantees. The handler tests the held byte and calls Grab or UnGrab
at `0x56b2da–0x56b2ef`. Enter/keypad Enter instead previews the song
(`0x56b1e5–0x56b222`); it is not the reorder toggle.

The pad answer is a **logical button**, not a verified face-button legend. The
authored footer hint also says `JOY_EVENT_FENG_BUTTON1`. A particular device's
physical button number or printed face symbol was not established; assigning a
letter or symbol to it would go beyond this trace.

While held, Up/Down moves the selected node (`0x56b282–0x56b298`,
`0x550f31–0x550f85`, `0x5432a0–0x543403`). Each movement already copies the
current list order and modes into the in-memory playlist: `0x551052–0x551056`
calls `0x5316b0` with its visual-drop argument clear. That copy runs at
`0x5316e5–0x5317f7`. Explicit drop calls the same function with the argument set,
runs the selected row's `UnGrab` script, and clears the held byte
(`0x5316bb–0x5316de`). Grab starts `Grab` on the selected row's associated
highlight object (`0x531630–0x5316a6`; script-name strings at `0x79b9dc` and
`0x79b9e4`). A move across visible slots transfers these scripts between the
old and new highlight objects (`0x551018–0x55104a`).

**Escape leaves for the options hub, even while held.** Its Back event
`0x911ab364` takes `0x56b239–0x56b27e`: stop preview, replace the package with
`UI_OptionsMain.fng`, and restore the audio selection. There is no held-state
test, UnGrab call, or order rollback in that branch. The destructor only tears
down the list (`0x554150–0x5541b2`). **[inferred] Leaving preserves the last
in-memory order, including movement made before an explicit drop; it does not
cancel the reorder.** Persistence to disk is a later options-hub save decision.
Another package replacement likewise has no demonstrated destructor rollback.

### Mouse result and limitation

**No working mouse grab/drop action was established.** In particular, do not
assume that clicking a song implements press-drag-release, or that clicking the
authored Grab caption necessarily sends `PAD_BUTTON1`.

The package's Grab text (GUID `0x000e701f`, name hash `0x00163bdb`) and Preview
text (GUID `0x000e58f7`) both translate `PAD_ACCEPT` (`0x406415e3`) into the
activation message `0x0c407210`, then post that activation to the application.
The jukebox handler treats both activation and Accept as Preview
(`0x56b1e5–0x56b222`). **[inferred] The authored click route on Grab previews
rather than toggling reorder.** This is a static routing result, not an observed
mouse test.

The shared clickable footer is a separate route: hit testing and input-mask
translation are at `0x55de49–0x55df89`, `0x52d170–0x52d2a1`. The jukebox
registration at `0x7f80bc` supplies mask `0x401`; the base constructor installs
it at `0x551f43–0x551f67`. It supplies the normal selection and Back actions,
not an established Grab entry. The jukebox's own pointer handler
(`0x565d90–0x566012`) handles play-order arrows, selection/mode clicks and,
**once already held**, pointer-position-driven Up/Down movement
(`0x565e2d–0x565ee4`). It contains no call to either grab/drop entry point.
A right-button grab/drop binding was not established.

### Package messages and targets

The jukebox controller is registered at `0x7f80bc`, constructed through
`0x554f20 → 0x553c70`, and dispatched through vtable entry `0x79cb7c` to
`0x56b1c0`. The authored response graph was read from the front-end bundle's
jukebox package at bundle offset `0x4f2900`.

- `PAD_BUTTON1` (`0xc519bfc0`) is posted to the application/controller. Its
  package response does not itself send Grab/UnGrab to a row. The controller
  starts those scripts directly as described above; row-object lookup is at
  `0x553e80–0x553efd`.
- Back (`0x911ab364`), and the package's alternate Back message `0x14dd0705`,
  post Back to the controller and to the off-screen Event Handler node, GUID
  `0x000de076`, name hash `0xcd0dec7f`. That node starts `Exit`
  (`0xde6eff34`). The controller's immediate replacement is at `0x56b25e–0x56b269`.
- Down (`0x911c0a4b`) is posted to the controller and the down-arrow node
  `0x000dc905`; Up (`0x72619778`) goes to the controller and up-arrow node
  `0x000dc904`. Their authored responses animate the arrows. The controller
  chooses selection movement or held-song movement at `0x56b282`.
- Left/right (`0x9120409e`, `0xb5971bf1`) are posted to the controller for
  per-song mode changes (`0x56b2aa–0x56b2c6`). Left/right trigger messages
  (`0x5073ef13`, `0xd9feec59`) also reach arrow nodes `0x000e6fd8` and
  `0x000e6fd7`, respectively, and the controller (`0x56b321–0x56b324`).

## Options: the save boundary

**Leaving a child options page is not the hub's save boundary.** The hub's Back
exit-complete branch calls `0x4b6010` at `0x4b61e8–0x4b61fe`. Entry records the
return package and takes a comparison snapshot (`0x4aece0–0x4aed20`);
`0x83635c` holds the return package and `0x836360` the entry Save-prompt byte.

The first byte tested at `0x4b6011` is **Save prompts enabled** (`0x844ad8`),
not a profile-loaded flag. `0x844ad9` is Autosave. Their meanings are directly
visible in the Save row's cycling and label selection
(`0x49b170–0x49b254`). The hub follows these rules:

- **Off:** the prompt byte is zero, so return immediately without invoking the
  save flow (`0x4b6011–0x4b6019`, `0x4b605c–0x4b606a`).
- **Prompt or Autosave:** compare the current serialized state with the entry
  snapshot (`0x4b601b–0x4b6027`, comparison at `0x52a4c0–0x52a595`). Invoke the
  save flow if different, or if the prompt byte differs from its entry value
  (`0x4b6029–0x4b602f`). Otherwise return directly.
- The save invocation uses `0x2042` (`0x4b6031–0x4b6049 → 0x4a3100`). Both
  paths release the comparison snapshot (`0x4b6051–0x4b6078 → 0x5032c0`).
  Thus changing Off to Prompt can trigger the flow even without an existing
  comparison snapshot. **[inferred] The dirty check covers the serialized
  profile, rather than only the last options row touched.**

### Dialog, buttons and answers

The shared flow selects **`MC_Main.fng`** (`0x4a314c–0x4a3167`; registration
`0x7f9140`, factory `0x4f3320`, handler `0x4fd570`). The save operation type is
`0x40`. Startup checks for a named profile at `0x4f35fc–0x4f3635`; the
no-profile route ends the operation rather than establishing a save to a new
name here. For an existing named profile:

- With Autosave clear, the state-5 route calls `0x4a3c10`
  (`0x4e8dce–0x4e8ed1`). It uses prompt key `0x2a9ba6f9`: confirmation of
  saving the profile with the displayed name. It supplies **Yes** (`0x0000f770`)
  and **No** (`0x0000061c`), with dialog-state tag `0x04000000`
  (`0x4a3c10–0x4a3c27`). `0x4a3890–0x4a39b8` fills the text and buttons and
  focuses the second button, **No** (`0x4a3997–0x4a39a0`). This is the traced
  hub save confirmation; the separately available “settings changed” language
  string does not establish that it is selected by this route.
- **Yes:** button name hash `0xb8a7c6cc` is recognized at
  `0x4f3780–0x4f3794`; tag `0x04000000` reaches `0x4f3872–0x4f387e`, which
  starts save state 6. The actual save request is issued through
  `0x4e8ed4–0x4e8f0e → 0x4d9ab0` (or its existing-save state-7 route through
  `0x4e8f17–0x4e8f52 → 0x4d9b80`).
- **No:** the same answer dispatcher takes `0x4f37df–0x4f37e8` and posts
  cancellation message `0x8867412d` to the save controller. Escape/Back also
  posts this cancellation while the confirmation is active
  (`0x4fb9d8–0x4fba1c`). It eventually continues to the stored return package
  (`0x4fd5ee–0x4fd633 → 0x4a31d0–0x4a3232`). **[inferred] This means leave
  without saving, not remain in Options or undo the changed settings.** Although
  cancellation can restore a snapshot in other callers (`0x5347c0`), the hub
  already released its snapshot immediately after starting this flow.
- **Autosave:** the state selection bypasses the state-5 question when the
  Autosave byte is set (`0x4e8dce–0x4e8e1d`). **[inferred] Normal existing-profile
  exit therefore saves without the Yes/No question.** A completed operation
  resumes the stored return route through `0x4a31d0`; success message
  `0x461a18ee` is handled at `0x4fd5c5–0x4fd5d5`.

The shared PC save manager's result state constructs memory-card locale ID 8
for success and ID 9 for failure, with button ID 5 (`0x6fd031–0x6fd072`).
The inspected English locale names these Save complete, Unable to save %1,
and Continue, respectively. It waits for the button unless the result is
suppressed (`0x6fd01b–0x6fd025`, `0x6fccb2–0x6fccc2`); autosave can suppress
success using bit `0x400`, while failure uses bit `0x800`. The manager and
the authored `MC_Main.fng` button are traced in [CRIB-SAVE.md](CRIB-SAVE.md).
The precise flags and resulting presentation for every options history, the
progress notice, and the complete failure/retry sequence remain **not
established**. Save result handling updates Autosave at `0x4c6583–0x4c658f`;
this does not by itself prove every error outcome.

### Which screens share it?

Audio, Display, Gameplay, Player, Controls, TRAX and Credits all return through
the same front-end options hub; its entries and child transitions are built at
`0x4b6240–0x4b64d4` and dispatched at `0x4b6166–0x4b61e5`. **[inferred] Their
profile-backed changes therefore share this hub-exit decision**, including the
playlist order. A screen with no serialized change does not independently force
a save. The online entry variant uses this hub too; its separate entry takes
the same prompt-byte snapshot at `0x4bc770–0x4bc799`.

Do not extend this exact gate to every pause screen. The in-game options path
returns through its own transition handler (`0x4a826e–0x4a82db`), not a proven
call to `0x4b6010`. Car-selection navigation also invokes flags `0x2042` when
dirty (`0x55bed7–0x55bf2c`), but its surrounding predicates differ.

Gameplay has additional, separate confirmations when leaving after disabling
save prompts or enabling Autosave (`0x49c8ae–0x49c934`,
`0x4a7f70–0x4a8007`): keys `0x22bc94af` and `0xf3568b86`, with Yes/No.
These confirm the Save setting change; they are not the profile-save question
above. The corresponding answer messages include `0x11111111` for continuing
the exit and `0x22222222` for resuming the page
(`0x4a80dd–0x4a8155`).

### Options and save-package message targets

The front-end hub is registered/handled through `0x4b6080`; its package response
graph is at front-end bundle offset `0x4bf200`. Back and alternate Back post
`0x911ab364` to the controller and Event Handler GUID `0x000dd353`
(name hash `0x47ff4e7c`). That node runs `Exit`; the resulting
`EXIT_COMPLETE` (`0xe1fde1d1`) reaches `0x4b615a–0x4b61fe` and only then
starts the hub save decision. Left/right also reach arrow GUIDs `0x000dcdb2`
and `0x000dcdb1`. Up/Down and Accept are forwarded to the controller.

In `MC_Main.fng`, the relevant nodes are Yes GUID `0x000de6e8`
(name `0xb8a7c6cc`), No GUID `0x000de6f0` (name `0xb8a7c6cd`), and Event
Handler GUID `0x000de076` (name `0x47ff4e7c`). Left (`0x9120409e`) is posted
to the controller and Yes node; right (`0xb5971bf1`) to the controller and No
node. The focused text posts activation `0x0c407210` to the controller;
its supplied node identifies the answer (`0x4a3ae0–0x4a3b63`, `0x4f3780`).
The paired button backings have names `0xb1000cc6` and `0xb1000cc7`; text and
backing highlights are started at `0x4a396d–0x4a3992`. Back and pointer Accept
are also forwarded to the controller. Cancellation `0x8867412d` and success
`0x461a18ee` are controller messages, not messages sent to those button nodes.

## Remaining limits

- No verified mouse grab/drop gesture, device-specific pad face/button mapping,
  held-row appearance, or runtime interaction precedence.
- No demonstrated order rollback on Escape or destruction; preservation is the
  inference supported by the per-move playlist copies.
- No complete save-failure/retry/completion presentation, or exhaustive proof
  that every menu using the shared save helper uses the hub's gating rule.
