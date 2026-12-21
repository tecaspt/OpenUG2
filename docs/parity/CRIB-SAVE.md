# Crib Save

The Save entry handler at `0x4af740` accepts message `0x0c407210`, calls
`0x5032c0`, then calls `0x4a3100` with flags `0xc41` and messages
`0x28c2c1b8` and `0x7d1e4c8c` (`0x4af74a`–`0x4af772`). The low nibble
selects the branch at `0x4a3171`, which posts message `0x96dda9e6` and
opens `MC_Main.fng` (`0x4a3171`–`0x4a318b`).

The completion path at `0x4a31d0` passes its result to `0x4a30a0`.
Because bit `0x400` is set, that helper posts the first supplied message when
the result equals `0x461a18ee`, and the second otherwise (`0x4a30bc`–
`0x4a30ed`). The mode-1 completion branch posts `0x251bf83e` and closes the
package (`0x4a3234`–`0x4a3250`). This identifies two result branches, but does
not establish what each means to the player.

One message handler forwards `0x461a18ee` directly to the completion path
(`0x4fd5c5`–`0x4fd5d5`); for `0x8867412d` it ordinarily forwards that value
instead (`0x4fd5ee`–`0x4fd633`). A separate `0x1000` flag can redirect the
latter path, but it is absent from the crib's `0xc41` flags. The follow-up below traces several operations and their visible screens.

For an existing profile, the host now opens the authored `MC_Main.fng`
confirmation with No focused when autosave is off. Yes starts the save check;
No cancels. If the profile directory exists, the ordinary manual path presents
the localized overwrite question, again with No focused. No returns to the
first confirmation; Yes requests one career write. A manual success or any failure presents the localized
result and waits for Continue. With autosave on, a successful write returns
without the success message. The host writes synchronously and models the
ordinary paths traced below; create-profile handling and other memory-card flag
histories remain incomplete.

The locale reader handles the file's indexed UTF-16 strings and substitutes
the profile name in the failure message. The menu supports keyboard,
controller and button clicks. Host tests exercise the state machine, locale
decoding, the authored package bindings and the menu-to-host write request;
they do not execute the game.

## Memory-card callback follow-up

The callback table beginning at `0x795a78` includes `0x4c63c0` and
`0x4a9a20` at `0x795aac` and `0x795ab0`. `0x4c63c0` maps its first
decoded argument to a result message; it ordinarily starts with `0x8867412d`
and switches on the memory-card object at `0x836498` offset `+0x18`
(`0x4c63fd`–`0x4c6424`, jump table `0x4c64e0`). The operation started by
`0x4c5f20` stores 6 at that offset (`0x4c5f91`), and the corresponding
jump-table entry is `0x4c6468`. That path clears the operation and posts the
result to the package stored through object `+0x64` (`0x4c6468`–`0x4c64d1`).
`0x4a9a20` also starts with `0x8867412d`, changes to `0x461a18ee` when the
callback's second word is zero on one branch, and posts the chosen message
(`0x4a9a49`–`0x4a9ab9`, `0x4a9afb`–`0x4a9b2f`). These branches do not alone
identify the user-facing errors or establish when the crib initiates each
operation.

For flags `0xc41`, the mode nibble `0x40` selects `0x4f3462` from the
`0x4f34cc`/`0x4f34e4` dispatch tables. It checks byte `0x83aa00` through
`0x502fe0`: a nonzero byte copies the adjacent name and requests state 4;
zero requests state 2 (`0x4f3462`–`0x4f349e`). The byte is the validity flag
for the 32-byte name at `0x83a9e0`: `0x502f40` writes 1 for a nonempty
supplied name and 0 for its fallback (`0x502f40`–`0x502fc8`), with callers
at `0x4e8f02`, `0x4e8f46` and `0x4fbafd`; initialization also writes it at
`0x5124f8`. The requested state can be remapped by `0x4e8d30` according to
memory-card flags (`0x4e8d55`–`0x4e8e1d`). Further dispatch and callbacks
still need to be followed before binding player-facing behavior.

State 2 sets a create-profile prompt using language key `0x02b641c0`
(`0x4e8e61`–`0x4e8e9b`); state 5 calls `0x4a3c10`, which formats the
save-profile confirmation using key `0x2a9ba6f9` and the selected name.
That dialog's action flag is `0x04000000`. Its response handler tests the
selected button at `0x4f3783`–`0x4f3794`; the affirmative path requests
state 6 and the other posts `0x8867412d` (`0x4f3872`–`0x4f3886`,
`0x4f37df`–`0x4f37e8`). State 6 calls `0x4d9ab0` after copying the name,
subject to the remapping above. These paths establish a confirmation branch,
not the complete error or progress flow.

For state 2's action nibble 1, Yes enters the name-entry setup `0x556490`
and No posts the non-success result (`0x4f3830–0x4f3864`). The inspected
English table identifies its two prompt keys as the name field and a request
to create a user name. On message `0xda5b8712`, the base handler reads the
field, copies it to screen `+0x6c`, updates the global profile-name object,
and requests state 5 (`0x4fba31–0x4fba3d`, `0x4fbae1–0x4fbb06`). In the
name-entry setup, `0x556515–0x556523` passes limit 7 through `0x555f80` to
`0x4ff3b0`, which stores it at the text field's `+0x20c`; keyboard insertion
checks that limit at `0x5512f8–0x55130d`. This describes that input path,
not every way a profile name may be supplied. In the
host's ordinary career launch, a selected profile must first persist
successfully before `ch_begin` copies its name (`src/main.c`, `src/career_host.c`);
the profile writer rejects an empty or invalid name. The host therefore reaches
its crib with a valid name on that path. This does not establish every retail
name-validation or unusual host state transition.

One input to that remapping, byte `0x844ad9`, is tied to the Save setting:
the setting handler changes it at `0x49b181`–`0x49b1e8`, and its display
selects language key `0x1b7abf8e` (Autosave) when it is set
(`0x49b221`–`0x49b237`). The memory-card callback at `0x4c657d`–`0x4c658f`
also writes it and object byte `+6`. State 4 can therefore proceed to state 5
or 6 depending on autosave and the card state (`0x4e8d81`–`0x4e8dce`);
the confirmation cannot be applied unconditionally without tracing those
other inputs and histories.
The adjacent setting byte `0x844ad8` distinguishes the other two labels:
when autosave is clear, `0x49b241–0x49b254` selects Prompt for a nonzero
byte and Off for zero in the inspected English table. The crib state-4
remapping at `0x4e8d70–0x4e8e1d` reads `0x844ad9` but has no literal read
of `0x844ad8`; Prompt and Off therefore follow the same traced remapping
when the other memory-card state is equal. This does not exclude indirect
access or differences elsewhere in the save system.

The memory-card object is allocated at `0x4d9990`; bytes `+6`, `+8` and
`+0xc` start at zero (`0x4d99b2`–`0x4d99c4`). The callback at
`0x4c6589`–`0x4c65ae` writes the current autosave flag to both `0x844ad9`
and object `+6`, then clears `+8` and `+0xc`. Callback `0x4a9b50` sets
`+8`, and additionally sets `+0xc` when operation `+0x18` is 4; the
dialog response path also sets `+8` at `0x4f381d`. Callback `0x4c6270`
clears `+8` when `+6` is set and `+0xb` is clear, and sets manager flag
`0x100` before posting success (`0x4c62d7`–`0x4c6315`). These are distinct
state transitions rather than three independent preference fields.
The settings-screen constructor `0x4eb700` calls `0x4c58b0`, which clears
manager bit `0x100` and sets object byte `+0xb` to 1 if the object exists
(`0x4c5a0d–0x4c5a27`). That screen installs vtable `0x797d14`, whose
message slot `+8` is `0x4d9800`. On Back, that handler clears `+0xb` and,
when autosave is set, restores manager bit `0x100`
(`0x4d984c–0x4d9879`). The operation-4 completion handler also checks `+0xb`:
when it is clear, it clears the current autosave byte before reporting the
result (`0x4c642b–0x4c6430`). A full-disassembly scan found 88 candidates
with an explicit-source store at offset `+0xb`; the visible stores through the object pointer are
these two and the zero initialization at `0x4d99c1`. Aliases and other
writers remain possible.
A response with action nibble `0x02000000` can also set `+8`:
`0x4f3810–0x4f3825` clears the current autosave byte, sets `+8`, and requests
state 5. If that path is later cancelled before the preference callback clears
the old object flags, a subsequent state-4 request with object `+6` and `+8`
set and autosave clear takes state 6 and sets `0x100000`
(`0x4e8d91–0x4e8dbc`). The host does not currently preserve this separate
memory-card history. The direct producers of this action are examined below.
For the inspected executable, all 25 direct `0x4a3100` callers pass literal
flags without an action nibble. The five direct `0x4a3890` calls supply
nibbles 1, 4, 5 or 6, and the three direct `0x4a39c0` calls supply 3.
The literal-address scan found 11 writes to `0x836514`; the remaining writes
initialize, clear, preserve or set lower flag bits. No absolute function
pointer to these three entry points was found. A bytewise scan for relative
calls and jumps to `0x4a3890` and `0x4a39c0` finds exactly those eight calls
and no jumps. The crib's initial `0xc41` has a zero action nibble; the listed
builders OR in their supplied action and the identified mask operations clear
the whole nibble. These direct paths therefore cannot produce exactly action
2 from that initial value. Aliases, interior entry points, indirect calls and
another operation replacing the flags are not excluded.

In the inspected `MC_Main.fng` package at FrontB chunk `0x5a6d00`, the
event-handler `CALL` and `FORWARD` scripts both have zero duration. `CALL`
posts `0x35f8620b` at time zero and `FORWARD` posts `0xe1fde1d1` at time
zero [data]. This bounds those authored transitions only; it does not give
the duration of an asynchronous storage operation. For the two-button
confirmation, `0x4a396d`–`0x4a39a0` focuses object `0xb8a7c6cd`, the
authored No button [data].

The callback text is loaded from `memcard/LOCALE_<language>.loc`: the filename
is constructed at `0x4a95f0`–`0x4a9668`, and the callback `0x4a96f0` resolves
its numeric ID through the loaded table at `0x6fb09f`. In the installed English
file, IDs 5, 8 and 9 map to Continue, Save complete, and Unable to save %1,
respectively [data]. The save-operation state at `0x6fd031`–`0x6fd072`
constructs ID 8 for result 0 and ID 9 for result 1, each with button ID 5;
the latter also supplies the replacement argument. `0x6fcc4b` dispatches the
message unless the corresponding suppression bit is set in the manager's
`+0x6c` flags: bit 10 for ID 8, bit 11 for ID 9. That flag word starts at zero
(`0x6fcd6f`) and is changed by `0x6fdc24`; its callers and the operation's
completion still govern whether either dialog appears. The dialog's presence
and the exact replacement value cannot be inferred solely from the locale
entries.

For example, with a valid profile, autosave off, object bytes `+6`, `+8`,
`+0xc` clear, and no extra state flags, state 4 maps to confirmation state 5.
After Yes requests state 6, the matching autosave bytes and clear `+0xc` map
it to state 7 (`0x4e8dbe`–`0x4e8e16`). State 7 enters `0x4d9b80`, sets operation
4, and calls `0x6fbf13` (`0x4e8f17`–`0x4e8f52`, `0x4d9c27`–`0x4d9c50`);
that reaches the save state machine beginning at `0x6fce82`. Its result
message states use the locale IDs above. The manager flags are not reset in
this path, so their initial values alone do not prove which dialogs appear
after earlier memory-card operations.
The PC save request initializes manager state `+0x60` to 3 and substate
`+0x64` to 9 (`0x6fcf15–0x6fcf2a`). Outside input-log playback, the
memory-card update invokes the manager through `0x6fbff1` (`0x4f4a6b–0x4f4a73`);
the manager first calls backend vtable slot `+0x50` and advances the save
substate only when that call returns nonzero (`0x6fdba8–0x6fdbb5`,
`0x6fdbf7–0x6fdc00`). Each such manager invocation calls the save state
machine once. On the branch where state 9 does not open its additional dialog,
it sets state 11 (`0x6fd248–0x6fd2c2`, `0x6fd224`); state 11 performs the
PC file operation and sets state 12 (`0x6fd083–0x6fd219`); state 12
dispatches the result message and sets state 13 (`0x6fd031–0x6fd07e`).
State 13 waits for answer 1 before state 14 completes the callback
(`0x6fd01b–0x6fd025`, `0x6fcfb0–0x6fd016`). Suppressing a result dialog
sets that answer immediately (`0x6fccb2–0x6fccc2`). Backend readiness and
the additional state-9 dialog can add waits, so these transitions do not give
a fixed elapsed time. In the inspected PC backend, construction installs
vtable `0x7c33e8` (`0x6fe3c0–0x6fe3d1`), whose `+0x50` slot is
`0x6fe438`; for the live backend object that routine clears a work buffer and
returns a nonzero pointer. The host models one state transition per menu
update while its actual file write remains synchronous.
The frontend update calls `0x4f4a20` once through `0x566354–0x566368`,
passing the frame interval scaled by 1000. The backend slot above ignores
that argument. This supports counting frontend updates in the ordinary PC
path, rather than inventing a fixed millisecond delay.

State 9 searches the profile directory (`0x6fd248–0x6fd2be`, `0x6fc327`);
when it finds a directory, it supplies locale ID 7 with Yes/No button IDs 3
and 4 (`0x6fd2c8–0x6fd2ea`). The inspected locale labels ID 7 as an
overwrite question. Manager bit `0x100` suppresses it and supplies answer 2
(`0x6fcc65–0x6fcc6b`, `0x6fcc8d–0x6fcc97`, `0x6fccb2–0x6fccc2`).
Otherwise answer 2 enters the write state, while answer 1 returns result 2
without writing (`0x6fd21b–0x6fd243`). For operation 4, callback `0x4c642b`
maps result 2 to `0xdc12af2e`; `0x4fd650–0x4fd65c` requests state 2,
which remaps through states 4 and 5 for an existing profile and autosave off
(`0x4e8d55–0x4e8dc9`). Thus No returns to the initial save confirmation in
that ordinary state. The two-button callback focuses No
(`0x4a364e–0x4a36c9`, `0x4a375f–0x4a376b`). In the ordinary preference
history, autosave enables bit `0x100` and disabling it clears that bit along
with `0x400`; the host uses that distinction and checks the profile directory
when opening the modal. Other histories and directory changes while the modal
is open are not modeled.
The inspected PC state-11 code sets failure result 1 when opening the output
file fails (`0x6fd10f–0x6fd120`, `0x6fd1fa–0x6fd204`). It also sets that
result after a short header or payload write (`0x6fd13b–0x6fd146`,
`0x6fd17e–0x6fd188`, `0x6fd1c4–0x6fd1ce`), but after a successful open its
common close path clears both result words unconditionally
(`0x6fd1d8–0x6fd1f2`). Thus those short writes can reach the success result
in this executable. The host instead reports its write failure; it does not
reproduce that loss of error information.
The failure text's substitution argument for this operation is the profile
name: `0x4d9b80` copies the supplied name as wide characters to `0x835bb8`
(`0x4d9be2`–`0x4d9bea`, `0x43e030`), `0x4c65f0` stores that pointer in the
operation descriptor at `+0x58`, and `0x6fceaa` passes it through the save
manager to the ID 9 formatter.
For a single supplied button, `0x4a36ce`–`0x4a3755` shows button index 2
and hides the other five; `0x4a375f`–`0x4a376b` focuses the indexed object.
The button table at `0x78dfbc` maps index 2 to `0xb8a7c6ce`, so the
single Continue response has a specific authored focus target.
The base handler's Back message `0x911ab364` checks the mode nibble and, for
mode `0x40` without flag `0x4000`, returns without posting cancellation
(`0x4fb9d8`–`0x4fba2e`). The crib's `0xc41` flags take that path. The
confirmation's No button instead posts the ordinary non-success result
(`0x4f3872`–`0x4f3886`, `0x4f37df`–`0x4f37e8`).

The preference operation at `0x4d9b6c` forwards the autosave byte to
`0x6fc8fe`. A zero value clears manager bits `0x500` at `0x6fc913`–`0x6fc91c`;
a value of one requests manager state 7, whose update calls `0x6fcc0d` and
sets those bits (`0x6fdbb7`–`0x6fdbd2`, `0x6fcc0d`–`0x6fcc2f`). Bit
`0x400` is the save-complete suppression bit identified above. Other calls to
the flag wrapper affect additional bits, so this does not establish a dialog
outcome for every preceding operation.
The seven direct callers of the external flag wrapper `0x6fbfcc` use masks
`0x1`, `0x4`, or `0x100`; the manager's own two calls use `0x500`.
The scanned manager routines write `+0x6c` at initialization and through
`0x6fdc24`, and neither wrapper address occurs as an absolute pointer in the
inspected executable. These observations leave indirect or unrecognized
writers possible; none of those direct masks sets the failure-suppression
bit `0x800`.
An independent bytewise scan for relative calls and jumps to `0x6fbfcc` and
`0x6fdc24` finds the same seven wrapper calls, two manager calls and wrapper
tail jump; neither entry address appears as an absolute pointer in the file.
The seven external calls use only `0x1`, `0x4` or `0x100`, and the two
manager calls use `0x500`, so these paths cannot set `0x800` after the
zero initialization at `0x6fcd6f`. This does not exclude computed calls,
interior entry points, or a store through an alias of the manager object.

In the state-7 preference update, `0x6fcc34`–`0x6fcc43` calls callback slot
`+0x3c` with third argument 1; callback table entry `0x795ab4` is `0x4c6500`.
The manager receives the interface at `0x7f68c4` during construction
(`0x4c5ee1`–`0x4c5ef3`, `0x6fc04d`–`0x6fc056`, `0x6fcd52`); its first
word points to that callback table.
On its ordinary result branch that callback sets autosave and object `+6`,
clears `+8` and `+0xc`, and posts `0x9854ed75` (`0x4c6549`–`0x4c65d5`).
The `MC_Main` handler copies the profile name and requests state 7 upon that
message (`0x4fd640`–`0x4fd6af`), which enters the profile write described
above. This connects the autosave-preference transition to the actual save;
the independent failure-message suppression bit still needs its full history.

The single Continue button `0xb8a7c6ce` sets memory-card object `+0x60` to 1
when its dialog is active (`0x4a3ae0`–`0x4a3b4e`). The update at
`0x4f4a8f`–`0x4f4ab3` forwards that answer to `0x6fdb58`, which writes
manager `+0x68`; the save state waits for that value to become 1 before
completion (`0x6fd01b`–`0x6fd025`). For operation 4, callback `0x4c63c0`
selects `0x8867412d` on result 1, and its handler takes the non-success
completion path for crib flags `0xc41`. Thus this failure branch waits for
Continue rather than using a fixed success/failure timeout.

The PC interface table begins at `0x795a78`; its `+0x40` slot points to
`0x4a9b50`, the callback that sets object `+8` and conditionally `+0xc`.
The synthetic-event dispatcher `0x4d9db0` reaches it for event 15
(`0x4d9df2–0x4d9e56`, table entry `0x4da078`,
`0x4d9fe8–0x4d9fed`). That dispatcher is used by the memory-card update
when global `0x8650d0` is nonzero (`0x4f4a44–0x4f4a68`). The scanned PC
manager calls interface slots through `+0x3c` but does not contain a direct
`+0x40` call; this does not exclude other indirect dispatch or establish the
global's value for every session.
That global is the input-log playback state: `0x57d6e0` checks
`0x8650c8`, opens `ReplayJoylog.jlg`, and sets `0x8650d0` to 1 after
constructing the log reader (`0x57d700–0x57d788`). End-of-log paths clear
the state and reader pointer, including `0x57e3d2–0x57e3f6`. The enable word
`0x8650c8` begins in the zero-filled `.data` tail; its literal address has
one read and no literal-address stores in this executable. Other paths can
set playback state and indirect configuration is not excluded, so this is
not a guarantee about every session.
The literal-store audit finds two immediate writes of 1 to `0x8650d0`:
`0x57d788` after replay-reader construction, and `0x57bfcb` in state 4 of
`0x57be30`. That state machine's state-0 transition first requires playback
already active (`0x57be34–0x57be57`), then temporarily clears it in state 1.
The ordinary register-valued stores inspected in the log-reader and frame
paths clear the word. Other state-object writers and indirect writes remain
possible, so the state-4 transition alone does not establish startup behavior.

A full-disassembly scan found 6,785 stores to offsets `+6`, `+8`, or `+0xc`
with a general-purpose base register. Restricting a local register trace to
loads from the object pointer `0x836498` reproduces the writers listed above;
the scan cannot resolve aliases across arbitrary calls. A separate scan found
292 register-based stores to `+0x6c`; in the PC manager range
`0x6fb000–0x6fe000` its candidates are the initialization at `0x6fcd6f`
and the OR/AND writes at `0x6fdc30` and `0x6fdc37`. Other ranges and indirect
aliases still require provenance, so these counts do not prove a global negative.
The direct object-pointer calls at `0x4e8f0e`, `0x4e8f52`, `0x4f343a`,
`0x4f3645`, `0x4f3652`, `0x4f365f`, `0x4f366e`, `0x4fb992` and
`0x4fd561` lead to the corresponding operation starters
`0x4d9ab0`, `0x4d9b80`, `0x4c5f20`, `0x4eb8d0`, `0x4d9c60`,
`0x4a9750`, `0x4a9710`, `0x4c5fd0` and `0x4d9a20`. Their visible setup
stores reset other operation fields, including byte `+7`, but do not write
bytes `+6`, `+8` or `+0xc` directly. Calls made by those starters and other
ways to pass the pointer still require separate provenance.
A second local scan tracked register copies from literal loads of `0x836498`
and considered byte, word, dword and qword stores whose spans overlap any of
the three bytes, rather than only stores starting at those offsets. It found
the same direct writers. This linear scan stops after return, loss of the
tracked registers, or 120 instructions; it does not follow stack spills,
arbitrary control flow, call-return aliases or indexed addresses.

A further scan considered explicit, non-indexed stores whose destination
span overlaps byte `+0x6d`, which contains manager flag `0x800`. It found
377 candidates in the existing linear disassembly, including stack-relative
stores: 324 dword stores starting at `+0x6c`, two word stores there, eight
byte stores at `+0x6d`, 25 qword stores at `+0x68` or `+0x6c`, and 18
16-byte stores at `+0x60`. These are instruction candidates, not proven
manager writes. For example, `0x6fb62c` is a bulk-copy store inside a loop,
so its effective destination depends on the caller and loop progress. The
scan does not cover indexed addresses, implicit string stores, arbitrary
pointer adjustments, or instructions absent from the linear disassembly.
The manager constructor allocates a separate `0x2ec`-byte object and saves
its address in the wrapper's first word (`0x6fbed6–0x6fbf04`); the wrapper
itself is held at `0x8ad91c` (`0x6fc037–0x6fc05f`). The overlapping-store
candidates and bulk-copy destinations still need caller provenance before
this can establish the flag's complete history.
The copy loop is selected through function pointer `0x814374`; entry
`0x6fafe3` dispatches through it (`0x6fb1f7`, `0x6fafe3–0x6fafe7`). The
linear disassembly has nine direct calls to that entry, none in the PC
manager's `0x6fc000–0x6fdc87` routines. One indirect route from nearby
storage code, `0x6fe4f9` through `0x6f86ad`, copies into a stack buffer
(`0x6fe4e8–0x6fe4f9`, `0x6f86b2–0x6f86cc`). This does not exclude other
call paths or copies through other entries.
Of the eight non-indexed byte-store candidates at `+0x6d`, seven write zero
or one: `0x4b92f3`, `0x4b958a`, `0x4b95ca`, `0x5157e7`, `0x7252af`,
`0x725414`, and `0x72546e`. Thus those particular writes cannot set bit
`0x08` of that byte, even if a destination aliases the manager. The remaining
candidate at `0x57717f` occurs in a region decoded as instructions immediately
after a return and padding; its instruction boundary and reachability have
not been established. The zeroing constructor containing `0x4b92f3` is
called directly at `0x4d0427`, and the one containing `0x5157e7` is called
at `0x525cc8` and reached by a tail jump at `0x51595f`. This does not resolve
the dword, wide, indexed or implicit-store candidates.

Among the 16-byte candidates, `0x717539` and `0x7182d7` write to
frame-local buffers: their respective base registers come directly from
`lea edi, [ebp-0x100]` and `lea edi, [ebp-0x150]` (`0x7174be`,
`0x71824d`). Five more candidates use `esp` as the base. Another,
`0x68b27a`, is in helper `0x68b19f`, which copies its `ecx` destination
to `eax` (`0x68b1b1`). All 14 direct calls in the linear disassembly pass
an `ebp`-relative buffer in `ecx`, for example `0x68b344–0x68b34a` and
`0x68b904–0x68b90a`. These specific stack destinations are distinct from
the separately allocated manager, but do not rule out an indirect call to
the helper or other wide-store routes. The stores at `0x71f225` and related
addresses use a caller-supplied destination; `0x71f1a6` is installed in
the indexed table at `0x8b9c80` (`0x70d068`), so those destinations require
tracing through table dispatch rather than only direct calls.
One such dispatch is the high-index entry at `0x8b9d7c`: `0x70e408`
calls it after pushing object `+0x270` as the third argument
(`0x70e396–0x70e3ac`), which becomes the destination loaded by
`0x71f1b1`. In the constructor path, that field points into a separately
allocated `0xa0`-byte buffer, aligned up to 32 bytes
(`0x702296–0x7022b9`, `0x7023d2–0x7023d5`). The table initializer places
`0x71f1a6` in that entry when its first feature branch is selected
(`0x70d034–0x70d077`). The ordinary chain passes the same object from
`0x70796b` through `0x70e69c` to `0x70e29a` (`0x70e7ae–0x70e7b4`);
the caller of `0x7077b2` supplies its object in `ebx` (`0x702d1e–0x702d1f`).
That particular constructed-object route does not
write into the live manager allocation, assuming both allocations and the
field remain intact. Other dispatches, alternate initializers and aliases
still need separate provenance.
The manager constructor's implicit copies also have bounded destinations:
four `movsd` instructions write bytes `+0..+0xf`, and the following
17-iteration `rep movsd` writes `+0x18..+0x5b` before the flag is cleared
at `+0x6c` (`0x6fcd49–0x6fcd6f`). The save starter's eight-iteration
`rep stosd` clears `+0x9c..+0xbb` and its following bounded string copy
starts at `+0x9c` (`0x6fce88–0x6fce9f`). These particular implicit and
library writes do not reach the flag byte in an intact manager object.
Another direct route to the selected copy implementation is `0x6f86fa`:
it sets the destination to the fixed global buffer `0x813aa0` before the
call (`0x6f86da–0x6f86fa`). Unlike the neighboring `0x6f86cc` call, its
destination does not depend on the caller's pointer. Copy size and the
integrity of the global buffer remain separate assumptions.
An indexed-store follow-up found `0x5f8048`, which writes a dword to
`[esi + edx*4 + 0x6c]`; the index is a signed byte from the object at
`0x890118` (`0x5f8041`). The containing routine receives its base in
`ecx` (`0x5f7c30–0x5f7c35`), with direct callers at `0x5fc476` and
`0x6016d1`. One construction path places these objects at `+0x30` in a
`0x1f0`-stride array and stores their pointers at parent `+0xbd0`
(`0x601880–0x6018a5`). The parent is the separately allocated `0x2780`-byte
object installed at `0x890118` (`0x60a6de–0x60a70a`,
`0x60a86f–0x60a877`); its update loads an array pointer before calling
`0x6016a0` (`0x607756–0x607774`). On this path the indexed write uses an
array element as its base. Its signed index is assigned either from parent
byte `+0xbf6` or the result of `0x5ee4f0` (`0x5ee748–0x5ee769`,
`0x5ee883–0x5ee8a7`). In the traced construction, `0x5fc81f` calls
`0x5ee620`, which resets the counter at `+0xbf4` and makes at most five
calls to that helper on either branch. Modes 7 and 8 skip those assignments
(`0x5ee636–0x5ee648`).
The helper returns the previous counter after incrementing it, or `-1`
without incrementing (`0x5ee5a1–0x5ee61a`). Both direct writers of byte
`+0xbf6` store the helper result (`0x5ee679`, `0x5ee7b9`), as do two
writers of `+0xbf7`; its other two writers copy `+0xbf6`. Thus, for this
construction path when the assignments run without intervening aliases, the
index is `-1..4`, and the indexed write remains within the array element.
Other object paths and indirect
counter or index writes still need tracing.
This is one indexed candidate, not an exhaustive audit of indexed or adjusted
bases.

The other direct calls to the element initializer `0x5fc2a0` include a
second loop in `0x601860` and the loop at `0x607204`; both construct the
element at parent `+0x30 + count*0x1f0` and record that same address in
parent `+0xbd0` (`0x6018e0–0x60190f`, `0x607204–0x60722f`). Another call
at `0x5fcae1` instead takes its destination from `+0x1c` of an object
obtained through the global pointer array at `0x8900b4`; that destination's
allocation and aliases are not established by these loops. The initializer
itself skips `0x5f7c30` in modes 7 and 8 (`0x5fc465–0x5fc47d`), the same
modes in which `0x5ee620` skips index assignment. This only constrains that
initializer call. The other direct caller, update `0x6016a0`, likewise skips
`0x5f7c30` while the current mode is 7 or 8 (`0x6016a0–0x6016d1`). A
subsequent mode change can still reach the indexed store without proving a
fresh index assignment, so the current-mode guards do not establish the index
for those histories. One mode-changing routine, `0x5f8490`, sets the mode to
zero (`0x5f849c`) and rearranges the parent element pointers; its visible
body has no direct call to index initializer `0x5ee620`
(`0x5f84dc–0x5f85a7`). Its callees and the paths into that routine require
separate analysis before drawing a conclusion about a particular transition.

One direct mode-7-to-zero route is `0x60ad12–0x60ad5a`: it calls
`0x5f8490` when the mode is 7, the value at `0x850078` is not 4, and
the three intervening guards permit it. The transition resets the mode and
rebuilds the parent element-pointer array, but does not directly assign
`+0xbf6` or `+0xbf7`. Its `0x5782b0` callee resets other subsystems and
walks the node list; its tail callee `0x42efb0` calls `0x42cd60` and sets
parent `+0xc40`. Their nested calls and aliases remain relevant to index
provenance. By contrast, the call at `0x6097fe` is immediately followed by
`0x607180`, which sets mode 7 again (`0x6097f8–0x609809`,
`0x60719c–0x6071a8`). In the parent update, a pending `+0xc30` similarly
invokes `0x607180` before the element update loop (`0x607735–0x607774`).
These distinct routes prevent treating every call of `0x5f8490` as the
same lasting transition.
The mode-7 exit is inside `0x60aaa0`, called at `0x60b5bd` and
`0x60b5de`. Before the exit test, it calls `0x608ca0` on the parent
(`0x60ab63–0x60ab69`). In mode 7, that routine takes its ordinary branch,
calls `0x606cb0` for eligible elements and then `0x5eec80`
(`0x608ca0–0x608cad`, `0x608d1c–0x608d59`). The latter sorts the element
pointers and updates element bytes `+0xa/+0xb`; it does not directly write
the parent index bytes. `0x606cb0` reads `+0xbf7` for an indexed element
read (`0x606e2c–0x606e39`), so the index can matter even before the
mode-zero transition. This call chain does not establish its initial value.
An overlap scan of the existing linear disassembly also found only the four
previously identified byte stores among explicit, non-indexed, two-operand
destinations whose stated byte, word, dword, qword or 16-byte span covers
`+0xbf7`. This narrows ordinary overlapping stores at that displacement;
it excludes indexed or adjusted bases, implicit writes, one-operand stores
and code missed by the linear decoding. The same scan for `+0xbf6` found
only its two previously identified byte stores, subject to the same limits.
The parent constructor invokes six element constructors on `+0x30` through
`+0xbcf`, then calls the index initializer (`0x5fc74a–0x5fc81f`,
`0x75c461–0x75c491`). Its direct stores do not initialize `+0xbf6/+0xbf7`;
when mode is already 7 or 8, the initializer clears the neighboring counter
but skips those bytes. The allocation wrapper forwards to another allocator
(`0x575620`, `0x75c6c8–0x75c6d9`); the allocation contents and indirect
writes must be established before assigning a value to those bytes.

The allocation path can be narrowed further. `0x75c69c` calls `0x75c621`,
which attempts its small-block allocator only when allocator mode is 3 and
the requested size is at most the value at `0x8ba494` (`0x75c630–0x75c665`).
The allocator initialization passes `0x3f8` to `0x763222`, which stores it
at that address (`0x7620d0–0x7620d5`, `0x76323f–0x763258`). The existing
linear disassembly shows no other explicit reference writing that global.
Consequently, with that initialization intact, the parent's `0x2780`-byte
request bypasses the small-block allocator. The fallback rounds the request
up to 16 bytes unless mode is 1, then passes the size, zero flags, and the
heap handle at `0x8ba4a4` to the imported function at `0x78325c`
(`0x75c667–0x75c684`). No clearing of the returned allocation is visible in
that wrapper. The import's behavior and any indirect writes before the
index bytes are read still need independent provenance; this path alone does
not establish their values.

The PE import table identifies `0x78325c` as `kernel32.dll!HeapAlloc`.
The heap at `0x8ba4a4` is created at `0x7620a1–0x7620ba` with flags
either zero or one, depending on the initializer argument; neither includes
`HEAP_ZERO_MEMORY` (`0x8`). The allocation call itself also passes zero
flags. Accordingly, the heap API does not guarantee zero-filled storage on
this path. This does not establish the bytes' actual contents or exclude
later initialization through aliases.

After constructing the parent, `0x60a7a8–0x60a7ae` calls `0x5ef090`
and `0x60a86f–0x60a877` calls `0x605250` with argument zero. The latter
calls `0x601860` and then `0x5fc900` (`0x605267–0x605275`). The visible
body of `0x5fc900` stores that argument in parent `+0` and dispatches through
node vtable slot `+0x14` (`0x5fc94a–0x5fc979`); it has no direct store to
parent `+0xbf6/+0xbf7`. These calls and their nested callees do not yet
establish the index-byte values before the indexed accesses.
For nodes created by `0x604260`, the object in node `+0x2c` is allocated
as `0x54` bytes and constructed by `0x5eb930` (`0x604430–0x60446a`). That
constructor installs vtable `0x7a5ca8` (`0x5eb965`). This identifies one
candidate table for the slot `+0x14` dispatch, subject to the object's
subsequent lifetime and replacement.
Replacement is explicit: `0x5eba30` clears node `+0x2c`, chooses among
six allocation and constructor paths through the table at `0x5ebbc4`, and
stores the resulting pointer back at `+0x2c` (`0x5eba50–0x5ebb66`). These
paths call `0x5eb930`, `0x4266d0`, `0x4299c0`, `0x4260b0`, `0x426580`,
or `0x426650`; the old object's slot zero is then invoked if it exists.
Thus the construction-time table alone does not determine the later slot
`+0x14` target.
Those constructors visibly install tables `0x7a5ca8`, `0x785230`,
`0x785518`, `0x785370`, `0x785428`, and `0x784680`, respectively
(`0x5eb965`, `0x4266ff`, `0x4299f4`, `0x4260db`, `0x4265ab`,
`0x426685`). Resolving the slot values and subsequent table writes remains
necessary before treating any one of them as the target at dispatch time.
For table `0x7a5ca8`, slot `+0x14` at `0x7a5cbc` contains `0x402350`;
that target is just `ret 8` (`0x402350`). Consequently this dispatch has no
body-side effects when the original `0x5eb930` table is still installed.
Table `0x784680` has the same slot target. The remaining slot targets are
`0x40a280` for `0x785230`, `0x429b70` for both `0x785518` and `0x785370`,
and `0x408ca0` for `0x785428`. On the startup call with first argument zero,
`0x408ca0` returns without its two calls (`0x408ca0–0x408cc5`). The other
two targets dispatch again through slot `+0x1c` of the node's `+0x30`
object (`0x40a280–0x40a296`, `0x429cd8–0x429ce8`); their downstream
effects and later table replacements remain to be traced.
For constructor-created objects on these routes, `0x4266d0` constructs the
node `+0x30` object with `0x425fc0`, installing table `0x784fc8`; its
slot `+0x1c` is `0x410430` (`0x42678a–0x4267c0`, `0x425fdf–0x425ff5`).
With argument one that target writes byte `+0x2b4` and returns
(`0x410430–0x410443`). The `0x4260b0` path selects `0x425ab0` or
`0x425e40`, whose tables `0x784eb0` and `0x784f40` select `0x410010`
and `0x405b10`, respectively; with argument one these write only bytes
`+0x254` or `+0x23c` of that object (`0x426172–0x4261bc`,
`0x425ae2`, `0x425e6a`). The `0x4299c0` path instead installs
`0x785118` through `0x427f20`; its slot forwards to the embedded object at
`+0x470` (`0x429a0f–0x429a1f`, `0x427f45–0x427f5f`, `0x416a30`).
This narrows constructed-object paths, subject to later pointer or table
changes, and does not establish a global absence of writes.
On the `0x4299c0` construction path, `0x427f20` constructs that embedded
object at `+0x470` with `0x425fc0`, which installs table `0x784fc8`
(`0x427f4a–0x427f5f`). Its slot `+0x1c` therefore reaches `0x410430`;
on the startup dispatch, `0x429b70` supplies one for argument zero regardless
of the floating-point comparison branch (`0x429b8d–0x429ba4`,
`0x429cab–0x429cb4`). With the constructed table still installed, the
forwarded call writes byte `+0x2b4` of the embedded object and returns
(`0x416a30–0x416a3c`, `0x410430–0x410443`). The destructor also installs
`0x784fc8` before switching to a base table (`0x4103bd–0x4103ff`), so
object lifetime remains relevant to interpreting the dispatch.

The initializer also links its source and destination in both directions:
it stores the source argument at destination `+0` and the destination at
source `+0x1c` (`0x5fc2b6–0x5fc2c1`). Thus the `0x5fcae1` route can reuse
an element address installed by an earlier call to the same initializer.
The global-array entry's `+4` is assigned by `0x5f3e10`, whose direct caller
`0x5f437b` selects a source from the object at `0x890080`
(`0x5f4332–0x5f437b`). The later loop at `0x607204` also obtains its
initializer source from that object's pointer array, but matching a particular
entry across those paths depends on the selection and object history. A scan
of the linear disassembly finds 2,743 explicit dword stores at a
register-relative `+0x1c`, including stack stores; these are candidates, not
proven writes to this source object. A broader scan using selected explicit
integer and floating-point stores at register-relative `+0x1c` finds 3,482
candidates across operand widths, including stack stores. Neither scan covers
all adjusted bases, store forms, or code missed by linear decoding. They do
not establish that the back pointer always retains the earlier array address. For example, the nearby
candidate `0x6044ee` is not the constructor's node `+0x1c` store: it loads
node `+0x914`, which that constructor just set from a separate `0x2c`-byte
allocation, and writes the node pointer at that allocation's `+0x1c`
(`0x60449e–0x6044ee`). The node's own back pointer was cleared earlier at
`0x60443d`. Another candidate group at `0x5f0bc6`, `0x5f0c01`, and `0x5f0c3c`
belongs to methods referenced by tables `0x7a6520` and `0x7a653c`. The
first method frees its receiver's `+0x1c` buffer and clears it; the other
two allocate that buffer using a size read through receiver `+0xc`
(`0x5f0bb0–0x5f0c3c`). Constructor `0x60b7e0` installs the latter table on
an object with fields initialized through `+0x2c` (`0x60b7e0–0x60b804`).
These facts identify that table-backed object's use of the offset; they do
not rule out calls with other receiver provenance. A second writer,
`0x5fba45`, also stores the node pointer at `+0x1c` of
whatever node `+0x914` currently points to (`0x5fba0f–0x5fba45`). Immediately
before that store, `0x60bd10` can replace `+0x914` with an entry from the
pointer table at `0x89e970`, indexed by a byte supplied through
`0x5716c0` (`0x60bd10–0x60bd4d`). Thus the constructor's original allocation
alone does not establish this later store's destination; table population,
index, and entry lifetime must also be traced. The initial auxiliary-object
constructor `0x63b590` searches table slots starting at 1 and stores its
receiver at the selected index, also recording that index at receiver `+8`
(`0x63b5c0–0x63b5da`). It also clears candidate field `+0x1c` at
`0x63b5bd`; its sole direct caller passes a fresh `0x2c`-byte allocation
(`0x60449e–0x6044ba`). The search reaches index `0x80` if earlier slots are
occupied; the code shown does not reject that case. A restore path allocates
`0x2c` bytes and calls `0x63b610`, which stores its supplied byte index at
receiver `+8` and registers the receiver at that index
(`0x63b7b2–0x63b7dd`, `0x63b635–0x63b63c`). Teardown clears a table entry
using the object's recorded index (`0x63a565–0x63a575`), and the restore
path also clears entries while removing the global list and frees each
removed object (`0x63b6e3–0x63b70a`, `0x63b783–0x63b789`). It does so
before allocating the restored objects (`0x63b7a0–0x63b7dd`). The later
node restore reads the previous `+0x914` object's `+8` before replacing that
pointer, so whether this old pointer still denotes a live object at that
point needs the intervening node history, not merely the table order.
Literal-address stores in the existing linear
disassembly are at `0x63a575`, `0x63b5da`, `0x63b63c`, and `0x63b70a`;
this does not rule out alias-based writes or establish valid indices and
entry lifetimes for every history. One caller invokes that table restore
before looping over its node array and calling `0x5fb5f0`
(`0x5ff9a4–0x5ff9d7`), the route that can reach the `0x5fba45` store.
That ordering explains how restored entries can be available for that route;
it does not by itself validate every serialized index. In the non-read
branch, the table serializer walks the global auxiliary-object list, emits
each object's `+8` low byte, and serializes that object
(`0x63b7f6–0x63b82f`). The restore branch reads a byte for each new object
and registers it using that index (`0x63b7a0–0x63b7dd`); node serialization
also uses the current auxiliary object's `+8` byte (`0x60bd16–0x60bd34`).
This connects the two serialized indices for matching objects, subject to
stream validity, unchanged indices, and object lifetime. On the read branch,
`0x5716c0` forwards one byte to `0x571640`, whose input routine copies it
only if the requested bytes fit the buffer (`0x5716f2–0x5716fd`,
`0x571670–0x571685`, `0x5715b0–0x5715eb`). `0x60bd10` initially takes the
byte from the previous auxiliary pointer's `+8`, or zero when that pointer
is null; after the read it zero-extends the byte and indexes the table without
a visible range check (`0x60bd16–0x60bd4d`). The node teardown
at `0x5f458f–0x5f45a6` also destroys and frees its current `+0x914`
object, whose destructor clears the corresponding table slot. The ordering
and ownership of this pointer across restoration and teardown therefore
matter to the later write. Other candidates still require their own
provenance. For another candidate, `0x5f4fe6` writes
`+0x1c` of the first argument to `0x5f49f0` (`0x5f4f9e–0x5f4fe6`). Its
one direct call in the linear disassembly passes receiver `+0x90` for that
argument (`0x5f5026–0x5f503b`), making the destination receiver `+0xac`
on that call. Indirect calls or different receiver provenance are not
excluded by that direct-call scan. Stores `0x5f6858` and `0x5f6891` write
`+0x1c` of the first and second arguments to `0x5f6820` while initializing
two `0x40`-byte matrices (`0x5f683f–0x5f68a9`). Both direct calls in the
linear disassembly supply stack addresses for those arguments
(`0x631360–0x631376`, `0x6317e8–0x631803`); this observation does not
exclude indirect calls or out-of-frame stack addresses. Candidate `0x5f73f0`
is in initializer `0x5f73d0`, which clears receiver `+0x1c`. Its four
direct calls pass an embedded address at parent `+0x10c`, `+0xfc`, or
`+0xa1c`, or a stack address (`0x4fe1e3–0x4fe1e9`,
`0x5117fc–0x511802`, `0x522489–0x522499`, `0x523333–0x52333a`).
The direct-call scan does not exclude other calls. Candidate `0x5f7eb3`
writes receiver `+0x1c` in `0x5f7c30`. Its two direct call sites pass the
current element receiver, also used to access element `+0x1d4` in the
initializer and `+0x1e0` in the update (`0x5fc453–0x5fc476`,
`0x6016bc–0x6016d1`). This identifies their direct destination as the
element's field, while indirect calls remain unaccounted for. Candidates
`0x5fa3fc` and `0x5fa49c` write receiver `+0x1c` while parsing chunk
records in `0x5fa3b0` (`0x5fa3b0–0x5fa49c`). Its sole direct call in the
linear disassembly passes a separate object from a `0x28`-byte allocation
(`0x60b850–0x60b883`). Indirect calls and allocation failure need separate
consideration. Stores `0x5fc774` and `0x5fc7ee` clear `+0x1c` of the
parent initialized by `0x5fc730`, which stores its receiver at `0x890118`
and constructs six embedded `0x1f0`-byte elements beginning at `+0x30`
(`0x5fc748–0x5fc78b`). They are parent-field stores on that construction
path, not direct writes to the source node's `+0x1c`. Candidates
`0x5f185f` and `0x5f186f` write receiver `+0x1c` in `0x5f1670` according
to the global count at `0x89e7c0` (`0x5f184f–0x5f186f`). Its two direct
call sites in the linear disassembly pass fresh `0x9c0`-byte allocations
(`0x5f429c–0x5f42c4`, `0x5f42ef–0x5f4312`); that observation does not
exclude indirect calls or later aliasing. Candidate `0x5f23e1` instead
writes `+0x1c` through receiver `+0x268` in `0x5f1fd0`
(`0x5f1ff1–0x5f1ff3`, `0x5f23db–0x5f23e1`). Constructor `0x5f1670`
initially assigns a separate `0xa4`-byte allocation to that field
(`0x5f1a8e–0x5f1aa5`). The writer's current destination still depends on
the receiver and any intervening pointer replacement. Candidate `0x6010bd`
clears receiver `+0x1c` in `0x601070`; its sole direct caller constructs a
separate `0x50`-byte allocation and stores the result at `0x8900d8`
(`0x57f279–0x57f29e`). `0x60a86c` writes `+0x1c` of the receiver passed
to `0x60a680`, whose sole direct call loads that global (`0x60a69d`,
`0x57f94c–0x57f952`). `0x60ab76` writes `+0x1c` of the object currently
at parent global `0x890118` (`0x60ab63–0x60ab76`). These call paths do not
exclude other receiver or global-pointer histories. Candidate `0x60b86f`
clears `+0x1c` of a fresh `0x28`-byte allocation before passing that object
to the chunk parser (`0x60b850–0x60b883`); `0x60b7ef` clears the field
of the table-backed object constructed by `0x60b7e0` described above. Candidates `0x60d0b0`,
`0x60d105`, `0x60d121`, and `0x60d18b` address `ebp + 0x1c` in a function
that establishes `ebp` as its stack frame (`0x60d000–0x60d003`). Candidate
`0x60d2ec` writes through an address beginning at `0x8a1f58` and advanced
by `0x30` per loop iteration (`0x60d226–0x60d22e`, `0x60d2ec`,
`0x60d32a`). The sole direct call in the linear disassembly passes a count
loaded from its stack (`0x621b8e–0x621b96`); the count and indirect calls
would need bounds before ruling out all effective-address overlap. Candidate
`0x60f624` writes `+0x1c` of an indexed `0x68`-byte record based at
`[argument + 0x554] + 0x1fbc` (`0x60f563–0x60f58d`,
`0x60f617–0x60f624`); its two direct callers pass their current object
(`0x6317d6–0x6317df`, `0x631970–0x631979`). Candidate `0x60f9c2` writes
`+0x1c` of a `0x40`-byte matrix obtained from the current pointer at
`0x82da5c`, after comparing its end with `0x82da60`
(`0x60f958–0x60f966`, `0x60f988–0x60f9c2`). That global pointer has
multiple writers in the linear disassembly, so these observations do not
prove the effective destinations for every history. Candidate `0x61b3fe`
uses the same `0x68`-byte record layout: `0x61b2e0` takes its argument's
`+0x554` pointer, adds `0x1fbc`, and indexes it in that stride
(`0x61b2e3–0x61b2e9`, `0x61b348–0x61b34f`, `0x61b3f1–0x61b3fe`). Its
sole direct caller first installs the result of `0x638190` into the argument's
`+0x554` (`0x63a5d6–0x63a5f8`); current pointer and count provenance still
matter. Candidate `0x61ff92`
uses an address starting at receiver `+0x91c`, advances it by `0x90` per
iteration, and runs three iterations against the fixed table endpoint
(`0x61ff4a–0x61ff64`, `0x61ff8f–0x61ff92`, `0x62000f–0x62001d`). Its
sole direct caller passes its own receiver (`0x638742–0x638748`). On that
call these stores are receiver `+0x938`, `+0x9c8`, and `+0xa58`, rather
than receiver `+0x1c`; indirect calls and receiver aliasing remain separate. In the same routine,
candidate `0x6200f6` writes at receiver `+0x1408` and then advances by
`0x80` through seven iterations (`0x620096–0x62009b`, `0x6200f2–0x6200f6`,
`0x6201ae–0x6201bc`). Candidate `0x620596` instead writes `+0x1c` of a
fresh `0x30`-byte allocation (`0x620566–0x620596`), subject to allocation
success. Candidates `0x61da8b`,
`0x61dadf`, and `0x61daee` write `+0x1c` of a pointer formed from
`esp + 0x234` in the same routine (`0x61d9c0–0x61d9df`); on those paths
it addresses a stack buffer rather than the source node's field. Candidate
`0x61258b` copies a word to `+0x1c` of the pointer returned by `0x5b96e0`
(`0x6122c7–0x6122d5`, `0x612553–0x61258b`). That helper returns `+0x74`
of the first pointer in the supplied record (`0x612286–0x612297`,
`0x5b96e0`). The sole direct caller supplies a stack record
(`0x61dddf–0x61dde4`), but its contained pointer and the resulting buffer
still require provenance. Candidate `0x636d09` is reached in chunk handler
`0x636be0` for type `0x80034602`: the handler adds `0x10` to its chunk
argument before writing `+0x1c`, so the direct destination is chunk `+0x2c`
(`0x636be3–0x636be8`, `0x636ccb–0x636d09`). Its address is in the same
fallback load-dispatch table at `0x7fa898`; input-buffer provenance remains
relevant to any alias claim. Candidate `0x63798b` clears receiver `+0x1c`
in `0x637940`; its sole direct call in the linear disassembly passes the
fixed address `0x8a3288` (`0x77f660–0x77f665`). Indirect calls are not
covered by that scan. Candidate `0x63af27` increments receiver `+0x1c`
in `0x63ae70` (`0x63ae90–0x63ae93`, `0x63af22–0x63af27`). Its sole direct
caller is `0x63bc70`, which forwards its receiver (`0x63bc7d–0x63bc7f`).
All seven direct calls to that wrapper in the linear disassembly pass the
fixed address `0x8a3288` (`0x40c386`, `0x4127e9`, `0x412b92`, `0x412df5`,
`0x412f29`, `0x4d8155`, `0x57f6d4`). This bounds those direct routes only;
indirect calls remain possible. Candidate `0x63a18d` decrements receiver
`+0x1c` in `0x63a000` (`0x63a014`, `0x63a182–0x63a18d`). Direct callers
include `0x63a6f0`, `0x63ae00`, and `0x63b070`, whose upstream paths include
calls with receiver `0x8a3288` (`0x580f1b–0x580f20`,
`0x40be33–0x40be38`, `0x581626–0x58162b`). Another direct caller,
`0x63a1b0`, forwards its own receiver (`0x63a1b0–0x63a1c5`); its other
callers and indirect calls need their own provenance. Candidate floating-point store `0x63d765`
writes `+0x1c` of the first argument in the implementation at `0x63d407`
(`0x63d723–0x63d765`). The dispatch pointer at `0x803eb4` is initialized
from the table at `0x803f90`; its corresponding file-backed entry is
`0x63d407` (`0x641727–0x64173e`). The dispatcher may replace that table
according to runtime conditions (`0x641745–0x6417ff`). The two direct calls
to the dispatch stub `0x63d401` pass a stack address as first argument
(`0x63fd82–0x63fd8b`, `0x63ff24–0x63ff2d`), which narrows those calls only. Other fallback matrix routines also write
`+0x1c` of their first argument: `0x63d817`, `0x63d897`, `0x63d936`,
`0x63d9d8`, `0x63da78`, `0x63db84`, and `0x63dc89`. For example, the
first two use the file-backed dispatch-table entries `0x63d7de` and
`0x63d86c` for slots `0x803ef0` and `0x803ed4`; both load their output
pointer from `[ebp + 8]` (`0x63d7e0–0x63d817`, `0x63d86e–0x63d897`).
These are generic output buffers, so their caller and buffer provenance must
be followed before excluding an alias to the node. The same applies to
matrix stores `0x63cffe`, `0x63d175`, and `0x63d2d3`: their fallback
implementations use the first output argument, with `0x63cee3` and
`0x63d1b8` using a local temporary when an input aliases that output
(`0x63cee3–0x63cf00`, `0x63d134–0x63d175`, `0x63d1b8–0x63d1d5`). The
linear disassembly has 51 direct calls to dispatch stub `0x63cedb` and 20
to `0x63d12c`; their individual output arguments and any indirect calls are
not accounted for by those counts. Further fallback routines use their
first argument as the matrix output at `0x63dddc`, `0x63de99`, `0x63df0c`,
`0x63df5b`, `0x63e12a`, `0x63e1d6`, `0x63e242`, `0x63e292`, `0x63e3a7`,
`0x63e4c0`, and `0x63e5c3`. Their prologues preserve the incoming stack
pointer in `ebx` and load that argument from `[ebx + 8]`, or use the
ordinary frame pointer (`0x63dd0d–0x63dd18`, `0x63ddb2–0x63dddc`,
`0x63e572–0x63e5c3`). These are generic output destinations; callers and
runtime dispatch remain relevant.
The pointer array is built from a linked list: `0x5f0d20` walks nodes and
stores them in three groups according to the value at node `+0x14`, field
`+4` (`0x5f0d27–0x5f0db8`). In the ordinary branch of the global-array
linking routine, `0x5f4351–0x5f437b` instead walks that same list and matches
node word `+0xa` against a per-entry value. The alternate branch selects a
node directly from the pointer array (`0x5f4342–0x5f434f`). This connects
both source-selection routes to the same container, but does not prove which
node a particular entry selects or when its back pointer was last written.
One node-creation path allocates `0x9e0` bytes and calls constructor
`0x604260` (`0x6064cd–0x606523`); the constructor clears node `+0x1c`
(`0x6042a6`, `0x60443d`). Another allocation calls that constructor at
`0x42c787–0x42c7ba`, on a route reached through `0x42f7a0`. These establish
the initial back pointer for those constructed nodes, while subsequent
writers and other node-creation paths still need examination.
The element cleanup at `0x5f7950–0x5f79f0` releases and clears several
element-owned pointers but has no direct store to its source node's `+0x1c`.
The parent destructor calls it for each element (`0x5fc86e–0x5fc896`).
Calls made during cleanup and node lifetime still matter, so the direct
back-pointer link alone does not establish that it remains valid after cleanup.
In particular, when the list count at `0x890080 + 0x14` is smaller than
parent `+0x24`, `0x5f8490` clears the corresponding parent pointer-array
entries and invokes that cleanup on the trailing embedded elements, then
sets `+0x24` to the new count (`0x5f84e1–0x5f84ea`,
`0x5f8550–0x5f8599`). The loop itself does not directly clear the nodes'
back pointers. This identifies a concrete lifetime transition to inspect;
its preceding `0x5782b0` call and cleanup's indirect calls must still be
accounted for before concluding that a stale back pointer survives it. The
cleanup tail calls `0x42efb0`, which calls `0x42cd60`; on a guarded node
path the latter invokes `0x42aa20` with argument 1
(`0x5f8598–0x5f85a7`, `0x42efb0–0x42efb3`, `0x42cd74–0x42cd9b`).
`0x42aa20` first calls `0x402070`, which invokes slot `+0x48` and slot zero
of the current `+0x6fc` object, and slot `+0xc` and slot zero of the current
`+0x6f8` object when nonnull (`0x42aa20–0x42aa23`,
`0x402070–0x4020c3`). One `+0x6fc` replacement path installs table
`0x784b58` (`0x4285c5–0x428602`); its slot `+0x48` is `0x40db50`, which
follows the supplied embedded object's first pointer and that object's
`+0x2c` before calling `0x404970` (`0x40db50–0x40db5e`). On the
`0x4260b0 → 0x420500 → 0x41c290` construction path, the embedded object's
first pointer initially refers to the source node (`0x420517–0x42053c`,
`0x41c2c7–0x41c2cd`). `0x404970` conditionally clears the low three bits
of 16 dwords at receiver `+0x14..+0x50` (`0x404970–0x4049ec`); it preserves
bit `0x08` even on aliasing. If that initial link and node `+0x2c` still
refer to the constructed objects, those writes target the subobject rather
than node `+0x1c`. Other tables, later pointer writes, slot zero and the
`+0x6f8` dispatch remain relevant. For `0x784b58`, slot zero is `0x40db20`:
it installs base table `0x784270` and, with the supplied delete flag set,
returns the object to pool `0x81cb70` (`0x40db20–0x40db41`,
`0x425860–0x425866`). That pool is initially created with `0x28`-byte
items and count `0x16` (`0x4035d0–0x4035f0`), and the replacement path
obtains its entry from that pool (`0x4285c5–0x428602`). This traces the
constructed-object case, not all intervening pointer and table changes.
Other observed `+0x6fc` construction paths install tables `0x784768`,
`0x7847d0`, `0x784830`, `0x7848a0`, `0x784900`, `0x784968`, `0x784af8`,
`0x784ba8`, and `0x784bf8` (`0x42aa3d–0x42ab3a`,
`0x428510–0x428572`, `0x4286bc–0x4286f8`, `0x429b00–0x429b3f`). In each
of those tables slot `+0x48` is `0x4031c0`, which immediately returns; slot
zero is `0x40db20`. This covers those observed constructors with their
installed tables intact, not other writers or subsequent table changes.
For `+0x6f8`, one writer directly installs table `0x785820`
(`0x42a0e0–0x42a122`); another takes a new object from slot `+0x3c` of
the current `+0x6fc` object (`0x429fc4–0x429ff8`). On the observed
`+0x6fc` tables listed above, those slot targets construct tables
`0x785684`, `0x785820`, `0x78591c`, `0x785a84`, or `0x785a18`
(`0x4269e0–0x426a27`, `0x426ec0–0x426f04`, `0x427060–0x4270ac`,
`0x426b90–0x426bd7`, `0x426f20–0x426f8d`). Each has slot `+0xc` equal to
`0x403560` and slot zero equal to `0x423570`. With the constructed embedded
node pointer intact, the former passes two zero arguments to `0x5ecf20`,
which clears node byte `+0x97c` (`0x403560–0x40356f`,
`0x5ecf20–0x5ecf6a`); the latter returns the object to pool `0x81cb6c`
(`0x423570–0x423591`). This bounds these constructed-table routes, not
other pointer or vtable histories. After creating the argument-1 object,
`0x42aa20` calls `0x428490` (`0x42aa3d–0x42ab9b`). With the constructed
`0x784768` table intact, its slot `+0x20` returns 1 (`0x40ca60`), so the
observed comparison either returns or reaches `0x413860`
(`0x4284bf–0x428509`). For the constructed owner tables, owner slot `+0x20`
is either the empty `0x4031c0` or `0x40d4a0`; the latter writes through
owner `+0x6e0`, initially set to owner `+0x360`
(`0x40d4a0–0x40d4e6`, `0x420644–0x420650`). `0x413860` also calls
`0x5b5330` on data reached through owner `+4`; that getter may invoke the
larger lazy-update path `0x5b4fc0 → 0x5b4dc0`
(`0x413860–0x413877`, `0x5b5330–0x5b5344`, `0x5b5038–0x5b5043`). The lazy update is skipped when descriptor byte `+4`
is not `0xff`, and `0x5b4fc0` returns immediately when its first dword is
`-1` (`0x5b5333–0x5b5344`, `0x5b4fc0–0x5b4fc3`). Its
nested effects and intervening pointer changes remain to be traced. On
entry, `0x5b4dc0` uses the descriptor's first dword to select a `0x890`-byte
record at `0x8a1ccc`, passes descriptor subobjects to `0x5ac4f0` and
`0x5997e0`, and may call `0x5b4780` and `0x5b5ab0`
(`0x5b4dc0–0x5b4e31`). It later writes the descriptor's `+4` and `+8`
fields (`0x5b4ebd–0x5b4eff`). `0x5ac4f0` copies `0xac` dwords from
record `+0x110` to descriptor `+0x30`, and clears ten dwords at descriptor
`+0x2e0` before further calls (`0x5b4de2–0x5b4dfc`,
`0x5ac4f0–0x5ac53f`). This bounds those direct bulk writes given a valid
descriptor pointer; it does not bound the helpers called afterward. The
source node constructor initially clears
node `+0x10`, through which this descriptor is later reached
(`0x60443d–0x604440`); later writers and the nested helper destinations
remain necessary to bound the complete path. A full linear scan for selected
explicit stores at register-relative `+0x10` found 5,725 candidates,
including stack and unrelated-object stores; it does not cover adjusted
bases or all store forms. `0x636be0` installs
`0x8a1ccc` from a 16-byte-aligned `0x34600` chunk payload and iterates
`0x189e0` bytes in `0x890`-byte steps (`0x636be4–0x636c22`). The inspected
decoded `GLOBALB.BUN` has such a chunk at `0x6c5d00`, with eight padding
bytes and 46 records of `0x890` bytes. `0x5b4dc0` checks the descriptor
index against `-1` but its shown table selection has no upper-bound check;
this asset's size therefore does not alone prove every runtime index valid.
One
specific continuation calls `0x5f8490` and then `0x607180`
(`0x6097ef–0x609809`). The latter calls `0x5fca90`, then initializes
additional elements from the node pointer array, starting at its primary
count and continuing for total minus primary count (`0x6071db–0x607240`).
Each `0x5fc2a0` call rewrites the selected node's `+0x1c` back pointer. If
the parent count and node array retain the expected values across the
intervening calls, those selected nodes receive fresh links; this does not
establish that every formerly linked node is selected or that other routes
have the same ordering. A different guarded caller at `0x60ad54–0x60ad5a`
has no direct call to `0x607180` in its remaining control flow through
`0x60aedf`; it conditionally manipulates queued objects and returns instead
(`0x60ad5f–0x60aedf`). Its nested calls and subsequent execution still
need examination before asserting when those links are refreshed. Both
direct calls to the enclosing `0x60aaa0` route are reached after
`0x5f85b0` returns nonzero (`0x60b57a–0x60b5bd`, `0x60b5cd–0x60b5de`).
On its ordinary branch that predicate checks each player object's `+0x50`
field (`0x5f85d5–0x5f85fb`); it does not itself establish that the node
back pointers were refreshed.
For cleanup's element `+0x1dc` pointer, the direct destructor call is the
empty function `0x4022c0`; the pointer is then passed to the deallocator
(`0x5f7971–0x5f7991`). The `+0x1d4` destructor iterates 39 pointer slots
and returns each nonzero pointer to a pool (`0x56fce0–0x56fd04`): the pool
helper writes the returned object's first word and updates the pool's count
and head (`0x43f920–0x43f939`). The `+0x1d8` destructor unlinks the global
list at `0x864630`, writing through its link pointers (`0x56d7a0–0x56d7c6`).
On initial creation, the `+0x1d4` object comes from a separate 0xa0-byte
allocation (`0x5fc39e–0x5fc3c6`); its constructor clears the 39 slots and
populates selected ones with objects obtained from the pool at `0x864628`
(`0x56ebfc–0x56ec05`, `0x56ec7b–0x56ecc8`). This describes their initial
origin, not all subsequent slot writes. The other nearby creation path at
`0x5f7a58–0x5f7a92` uses the same allocation size and constructor when the
element's pointer is null. Pool setup passes an item size of 0x58 and a
count computed from mode and table values to `0x440df0`, then stores its
result at `0x864628` (`0x56c57d–0x56c5dd`); `0x440e50` forwards the pool
pointer to the allocation routine `0x440d40`.
Pool creation allocates one block of `0x30 + item_size * count` bytes,
records the count and item size in its header, and initializes a free list
at header `+0x30` with that stride (`0x440b40–0x440b96`,
`0x43cd40–0x43cd6e`). If the list runs out and the growth flag is set,
`0x440d40` adds another pool block through `0x440bb0` before removing a
free-list entry (`0x440d40–0x440d83`, `0x440bb0–0x440c1e`). These
establish the initial pool-entry origin, but the cleanup writes through
the current 39 slot pointers; their intervening writers remain relevant. In
the existing linear disassembly from `0x56c000` through `0x56ffff`, a scan
of selected explicit stores shaped `[base + index*4]` finds only the
constructor's `0x56ecc8` assignment. This does not cover adjusted bases,
other address forms, implicit stores, or code outside that range, and it does
not prove the slots remain unchanged.
An update path calls `0x56fd10` with element `+0x1d4` as its receiver
(`0x6016f8–0x601709`). That routine reads the 39 slots, temporarily links
eligible entries into a stack-headed list, and later unlinks them
(`0x56fd80–0x56fdbc`, `0x56fe3c–0x56fe5c`). It also passes that list
through `0x4da6f0`, which may call `0x4c88e0` depending on a flag
(`0x56fdf3–0x56fe0c`, `0x4da6f0–0x4da70a`). The resulting list and
entry lifetimes require further tracing before cleanup destinations are
considered established. The other conditional consumer `0x5fee50` walks
the list, counts entries whose `+0x14` is 3, and serializes selected entry
fields into a stack buffer (`0x5fee63–0x5feefd`, `0x5fef06–0x5fef55`).
It also updates fields through its receiver's `+4` pointer and calls other
helpers (`0x5feec7–0x5feeee`, `0x5fefbb–0x5fefdc`); its visible direct
stores do not by themselves establish that all indirect effects preserve
list links or the source node's back pointer. In the first downstream
handler, `0x4c7e20` derives a
record index from the entry's `+0xc` and reads the current global table's
record `+0` and `+6` (`0x4c7e2a–0x4c7e79`). The entry constructor initially
sets `+0xc` to the slot index and `+8` to that table record
(`0x56ecad–0x56ecbc`). The handler may instead allocate a `0x2c`-byte list
node, initialize it through `0x4c7e20`, and link it to its receiver's list
(`0x4c8a0a–0x4c8a3c`). This establishes additional uses of the live table,
not the lifetime or provenance of all entries subsequently seen by cleanup.
A scan of the full linear disassembly for selected explicit stores at `+8`
finds 5,805 candidates, including stack stores and partial-width stores.
For example, `0x56ee3b` writes a byte at `+8` of the separate element
`+0x1dc` object, rather than a style-entry table pointer
(`0x56ee2a–0x56ee3b`). The candidate count is not a bound on all possible
writers: adjusted bases, other store forms, and instructions missed by
linear decoding require separate consideration.
The table pointer at `0x864624` is installed by `0x56c4c0` for an input
whose first dword is `0x34a07`; the pointer is the 16-byte-aligned
address after the input header (`0x56c4c0–0x56c4dc`). A matching unload
handler clears it (`0x56c4e0–0x56c4f6`). The constructor walks 39
`0x30`-byte table records and tests byte `+7` against the selected
mode mask before allocating each slot (`0x56ec10–0x56ec93`,
`0x56ecc8–0x56ece2`). This identifies the table layout and selection,
while the input buffer and its lifetime still need provenance.
The inspected decoded `GLOBALB.BUN` has a `0x34a07` chunk at file offset
`0x76e200`; its declared payload length is `0x758`, with eight padding
bytes followed by `0x750` bytes (39 records of `0x30`). For this particular
file the record byte `+7` selects 24, 4, 12, 23, 0, 0, or 22 rows for
masks `0x01`, `0x02`, `0x04`, `0x08`, `0x10`, `0x20`, or `0x40`,
respectively. These are asset-specific counts, not bounds on the live slot
pointers. The load handler address occurs in the fallback dispatch table at
`0x7fa8a0`; `0x570d70` walks that table only when `0x43c100` finds no
registered handler (`0x570d82–0x570db5`). A bytewise scan of the inspected
executable finds the little-endian value `0x34a07` only in the two handler
comparisons at `0x56c4c4` and `0x56c4e4`; it finds no separate literal
registration key. Computed keys and runtime registrations remain possible.
Its caller `0x577ab0` advances
through input chunks by their declared length plus eight (`0x577ab0–0x577ae1`).
The unload handler occurs in the corresponding fallback table at `0x7fa930`,
walked by `0x577c46–0x577c65` after the same registry lookup fails
(`0x577bda–0x577beb`). These paths connect the handlers to chunk dispatch,
but do not establish which allocation holds the live input or when it is
unloaded relative to every element cleanup. A scan of the existing linear
disassembly finds only the load and unload stores using the literal address
`0x864624`; this does not exclude stores through an aliased address or code
missed by linear decoding. One chunk-buffer owner passes its `+0xd8` pointer
and `+0xdc` length to `0x577c70` (`0x577e57–0x577e73`). On the relocation
branch that routine dispatches chunks from both the old and new buffers,
then unloads and frees the old buffer before replacing the owner's pointer
(`0x577d0c–0x577d6c`). Separately, the owner's teardown dispatches unload
for `+0xd8` before conditionally freeing it (`0x577d96–0x577dcb`). These
orders apply to this owner and do not prove that it owns the inspected chunk
at the time of element cleanup.
Those indirect destinations still require provenance before their effects on
the node back pointer can be ruled out. One list population path uses
0x20-byte records starting at `0x864640`, links each record at the tail,
and advances to the next record (`0x56da54–0x56da65`,
`0x56db65–0x56dbb4`); this does not establish that every list link remains
within that array. Static initialization constructs six `0x20`-byte records
at `0x864640`, and matching shutdown iterates the same six
(`0x77d640–0x77d653`, `0x782060–0x78206e`). The population loops must
therefore stay within indices 0–5 for their writes to remain in that array;
the initializer alone does not establish those runtime bounds. Another branch of the same population routine starts at
`0x864640`, copies eight dwords per record, and links each record at the
tail before advancing by `0x20` (`0x56d8c1–0x56d8c8`,
`0x56d96e–0x56d987`, `0x56d9ae–0x56d9d5`). The loop bound comes
from the sum of globals `0x89e7c8` and `0x89e7c0`; the bounds and other
list writers still need provenance. A later update `0x56ddd0` walks the node
array and, for one branch, reads node `+0x1c` followed by element `+0x1d4`
(`0x56ddd3–0x56de58`). It then sorts the list through `0x43e650`, which
rewrites link pointers and may invoke `0x43bf40` (`0x56dead–0x56dec0`,
`0x43e650–0x43e6a0`). The sole direct call in the linear disassembly is gated
by globals at `0x608c58–0x608c6a`. Its downstream UI route can copy up to
four entries into another object (`0x4da570–0x4da58a`,
`0x4c6ec0–0x4c6f1c`). This identifies another back-pointer consumer and
list mutation, while valid link and receiver lifetimes are still needed to
bound the effects. A later loop in the population routine also
copies and links records at `0x864640 + 0x20 * index`, with its index
starting at the preceding globals' sum and its count taken from
`0x89e7c4` (`0x56dbf2–0x56dc78`). One writer of `0x89e7c0` copies
the list count at `0x890080 + 0x14` under three guards
(`0x6071ae–0x6071d5`); other direct writers of `0x89e7c0` and
`0x89e7c4` appear throughout the linear disassembly, so this path
alone cannot bound the record indices. Startup calls `0x5ed5f0` on the
configuration at `0x89e7a0`; it initially assigns 1, 7, and 0 to fields
`+0x20`, `+0x24`, and `+0x28`, respectively, corresponding to globals
`0x89e7c0`, `0x89e7c4`, and `0x89e7c8` (`0x77eda0–0x77eda5`,
`0x5ed62b–0x5ed639`). Their initial sum is therefore eight, larger than
the six-record array; later configuration writes and the ordering of calls
to the population routine must be established before drawing a runtime
conclusion. A later configuration route calls that initializer again, then
sets the selected per-mode player/opponent bytes to 1 and 0
(`0x53fd30–0x53fd8f`). For dispatch-table entries 0 and 1 it calls
`0x53f150`, which copies those selected bytes to `0x89e7c0` and
`0x89e7c4` (`0x53fd96–0x53fdac`, `0x53f150–0x53f1a0`). The initializer
is reached on guarded branches at `0x601cd9` and `0x601e61`; the mode,
intervening calls, and all later writers still need to be correlated with
each population call. The per-mode bytes also have setters `0x502930`
and `0x502960`, which write receiver `+0x10/+0x11` at a `0x14`-byte
stride, or `+0x100/+0x101` for mode 12 (`0x502930–0x50297f`). One UI
handler reads those player/opponent bytes and wraps the opponent count at
an upper value derived from mode and player count (`0x4b380c–0x4b389b`):
ordinarily that upper value is 4 minus players, or 6 minus players for mode
4, with one additional special case. This bounds changes from a valid
initial value on that handler's two recognized actions; it does not bound
other setters, initial data, or every configuration history. Another direct
setter route `0x4b2c00` initializes the two bytes as 2/2 when `0x850078`
equals 4; otherwise it writes 1/5 for selected mode 4 or 1/3 for other modes
(`0x4b2c00–0x4b2c69`). Those direct assignments sum to at most six, before
any later edits or copies into the active configuration. A full linear
scan for selected explicit stores at a
register-relative `+0x28` found 2,261 candidates, including unrelated objects
and stack stores; adjusted bases and other store forms remain outside it. One indirect writer
is now identified: `0x5ed6b0` passes receiver fields `+0x20`, `+0x24`,
and `+0x28` to `0x571640` as one-byte signed values expanded to four bytes
(`0x5ed737–0x5ed765`, `0x571670–0x571685`, `0x5715b0–0x57160a`).
Both direct callers pass the configuration at `0x89e7a0`
(`0x5791e3–0x5791e9`, `0x57c01f–0x57c025`); `0x579190` resets it and
sets the stream's read flag before the call (`0x5791cb–0x5791e9`). On the
stream read branch, valid input can therefore assign `0x89e7c8` without a
literal store to that address. Stream flags, input contents, and buffer
bounds remain relevant to the resulting values. The `0x579190` caller is
reached through `0x4fef60` only when `0x580880` returns true
(`0x580e2c–0x580e35`, `0x4fef60–0x4fef65`). The other serializer path
is called by `0x57c1d0`, which sets and subsequently clears the input
stream's read flag (`0x57c1d9–0x57c1eb`); a separate route sets its write
flag before calling the same serializer (`0x57c10f–0x57c120`). A matching
stream name and the serializer's flag precedence still determine which path
actually reads the fields. With nonnegative,
unchanging counts and no arithmetic overflow, the ordinary population branch
can write `c8 + c0 + c4` records. For mode values `0x104e..0x1053` when
`0x5f00f0` is false, its alternate branch instead writes `c8 + c0` records
and adds three only when `0x8900bc` equals one (`0x56d896–0x56d8bb`,
`0x56d9f1–0x56da45`, `0x56dbe3–0x56dc78`). These are conditional loop
bounds, not proof that live counts satisfy the six-record capacity. The `+0x1e0` destructor also runs
four element destructors and frees a subordinate buffer (`0x56d140–0x56d199`,
`0x5768e0–0x576903`); the element destructor itself has further calls and
link writes (`0x633fd0–0x634027`).
For each nonzero `+8` or `+0xc` pointer, that destructor first calls
`0x4903b0` and then returns the pointer to pool `0x82da88`
(`0x633fd4–0x63400c`). `0x4903b0` can itself unlink through the
pointed-to object's first two words before clearing fields `+8` through
`+0x14` (`0x4903b0–0x4903d5`). Thus those pointer and link origins
are also needed to bound cleanup writes. Another list-member constructor,
`0x61d050`, obtains its `+8` and optionally `+0xc` entries from pool
`0x82da88`, then links its receiver at `0x8a4260`
(`0x61d066–0x61d0c2`, `0x61d112–0x61d125`). Its three direct callers in the
linear disassembly obtain the receiver from pool `0x8a1d08`
(`0x433904–0x433932`, `0x437c68–0x437c99`, `0x4388f4–0x438931`).
That constructor also writes candidate byte `0x61d13a` at receiver `+0x1c`
(`0x61d12b–0x61d13a`). These are additional creation routes for that shared
list, not proof of all later pointer or link values. The destructor also
calls `0x61f4d0` on nonnull member `+0x60` (`0x63400f–0x634016`). That
helper decrements its receiver's reference count at `+0xd8`; when it reaches
zero, it can unlink through the receiver's first two words, recursively
release receiver `+0xe0`, and link the receiver into the list at `0x8a2b50`
(`0x61f4d0–0x61f514`). `0x637db0` initially clears member `+0x60`, while
`0x61d050` takes it from its first argument and increments that argument's
reference count (`0x637e1f–0x637e22`, `0x61d102–0x61d10c`). On the
`0x637db0` path, the following `0x40f010` call either writes member `+0x10`
or copies a `0x40`-byte matrix to its `+0x20`; the subsequent `0x488ec0`
only reads through member `+8` (`0x637e13–0x637e51`,
`0x40f010–0x40f061`, `0x4012b0–0x40133a`, `0x488ec0–0x488ed1`). Thus
`+0x60` is still zero immediately after this constructor on that path,
assuming valid, nonaliasing inputs. The mode-8 update can call `0x56d1a0`,
which updates four members' `+0x70..+0x78` and copies matrices into their
`+0x80..+0xbc` (`0x56e6e1–0x56e6f8`, `0x56d1c1–0x56d1d0`,
`0x56d2ec–0x56d32e`). It also calls `0x5e7e70`, and the following
`0x56d340` makes further direct and virtual calls
(`0x56d2b7–0x56d2ca`, `0x56e6fd–0x56e709`, `0x56d340–0x56d42d`); those
nested effects, later field writers, and recursive-link provenance remain
relevant. In all three direct
`0x61d050` caller paths noted above, that first argument is held at the
caller receiver's `+0xc`; each earlier obtains it through `0x638010`
(`0x4338b9–0x4338cf`, `0x437c1b–0x437c30`, `0x438895–0x4388b0`).
`0x638010` obtains an object from pool `0x8a1bcc` and calls `0x637f50`
(`0x638025–0x63804b`); the pool is initialized for `0xf0`-byte items with
count `0xe0` (`0x60bc70–0x60bc89`). The link setter `0x6345b0` can replace
object `+0xe0`, unlink the previous relationship, and increment the new
owner's reference count (`0x6345b0–0x63461a`). This establishes these
construction paths, subject to later writes and object lifetime. A full
linear-disassembly scan for selected explicit register-relative stores at
`+0x60` found 615 candidates, including unrelated objects and stack stores;
it omits adjusted bases and other store forms. The deferred-free list at
`0x8a2b50` is drained by `0x638070`: each entry is unlinked, passed to
`0x634520`, and returned to pool `0x8a1bcc` (`0x638070–0x6380ad`). That
destructor can release its own `+0xe0` reference and calls `0x637ed0` on
its `+8` list (`0x63454b–0x634599`); the latter recursively destroys and
returns list members (`0x637ed0–0x637f04`). Before that destructor's later `+8` list cleanup, `0x6147a0` walks the same
list, unlinks each child, clears the child's `+0xe0`, and releases the parent
through `0x61f4d0` (`0x634546`, `0x6147a0–0x6147cf`). The full tree of
links and references, including effects of those releases, therefore matters
to any proof about indirect cleanup writes.
 The earlier constructor `0x637db0` also
writes candidate byte `0x637e51` at receiver `+0x1c` after linking it
(`0x637e2a–0x637e51`).
Pool `0x82da88` is created with `0x18`-byte items and an initial count
of `0x1388` (`0x488ef0–0x488f06`). This identifies its initial
allocation parameters but does not prove that the destructor's current
pointers still point into that pool.
On the mode-8 construction path, element `+0x1e0` receives a separate
`0x380`-byte allocation (`0x5fc4a7–0x5fc4ef`). Its constructor creates
four `0xd0`-byte subobjects (`0x56e637–0x56e654`), each using
`0x56d050` and `0x637db0`. The latter initially gets subobject `+8`
from pool `0x82da88`, clears `+0xc`, and links the subobject into the
list at `0x8a4260` (`0x637dc6–0x637e3d`). Later pointer and link
writes still matter to its cleanup.
The initial pool entry is initialized by `0x493600`, which links it at
`0x82dbc0` for a nonzero argument, then may call `0x48d780`
(`0x493600–0x493640`). That helper can unlink the entry and move it
to a list headed by an argument object at `+0x88`, or back to
`0x82dbc0` (`0x48d780–0x48d7d4`). Cleanup therefore follows links that
can change after the initial allocation. `0x493600` derives the possible
owner passed to `0x48d780` by looking up its constructor argument through
`0x48df90` (`0x49362c–0x493640`). That lookup first tests a byte indexed
by the argument's low 13 bits, then on this zero-second-argument route walks
the list at `0x830d1c` and calls `0x488bc0` to find a matching object
(`0x48df90–0x48dfa8`, `0x48dfdb–0x48e01f`). This identifies the owner
lookup but does not establish all list membership or owner lifetimes.
`0x488bc0` performs a binary search on the owner's `+0x74` array of
8-byte records, comparing the supplied key and returning the first matching
record (`0x488bc0–0x488c44`). One population route links the payload of
chunk `0x134002` into `0x830d1c` and assigns the following `0x134003`
payload as its `+0x74` table (`0x48d910–0x48d95b`); `0x494060` calls
that parser for subchunk `0x80134001` inside `0x80134000`
(`0x494060–0x4940a1`). The latter handler is registered for `0x80134000`
at `0x77cb00–0x77cb14`. A separate constructor also inserts its receiver
into this list (`0x48da60–0x48da90`), so the chunk-backed route alone does
not cover every possible list owner or its lifetime. For a `0x80134010`
subchunk, `0x493bb0` takes the aligned `0x134011` payload as an object and
initializes its list head at `+0x88` (`0x493be3–0x493bfd`). It searches the
parent's `+0x74` table for object key `+0x10`, then on its accepted path
stores the object pointer in the matching 8-byte record and increments the
low-13-bit presence counter (`0x493dea–0x493e40`). Thus the owner returned
by this particular resource path can be backed by that input buffer; the
buffer's lifetime and other population routes remain relevant. The matching
unload path `0x493f20` searches the parent's table, clears the matching
record pointer and decrements its presence counter, then calls `0x493650`
on the resource object (`0x493fd0–0x49401e`). That helper walks the owner's
`+0x88` list and moves its entries either to a relocated owner or, on the
other path, to a replacement owner or the global list
(`0x49365b–0x4936a2`, `0x4936a7–0x493724`). These transitions explain how
links can change before cleanup; they do not prove all owner or link values
are valid at a later teardown.
In the inspected decoded `GLOBALB.BUN`, one `0x80134000` chunk begins at
file offset `0x6c5600`; its `0x134002` owner has count one and its
`0x134003` table has one 8-byte record, initially containing key `0x0c7395a8`
and zero for the pointer. These are file-specific initial bytes, before the
loader's pointer writes, not a census of all loaded resources. For the
mode-8 member constructor, `0x56d050` hashes the string at `0x79dc1c`,
`XO_DYNOROLLERA_1A_01`, and passes that key to `0x637db0`
(`0x56d050–0x56d067`); `0x43db50` produces `0xe48a7361` for the inspected
string. In the inspected `TRACKS/STREAML4RG.BUN`, the `0x80134000` chunk
at file offset `0x748300` contains a two-record `0x134003` table at
`0x7483b0`; its first key is `0xe48a7361` with an initially zero pointer.
The following `0x80134010` chunk at `0x7483d0` has an aligned `0x134011`
object whose `+0x10` key is the same (`0x7483f0`). If that resource is
loaded and accepted by the described handler, the table registration connects
the lookup key to that buffer-backed object. This identifies a matching
local asset, not proof it remains loaded during every cleanup. Its key's
low 13 bits are `0x1361`, selecting presence byte `0x832105`. If this
resource is accepted with an initially zero counter and no competing matching
owner, the loader registers the matching object and increments that byte;
`0x48df90` can then return that object, and `0x48d780` links the pool entry
at its `+0x88` list (`0x493dea–0x493e40`, `0x48df90–0x48e01f`,
`0x48d793–0x48d7b8`). This conditional path does not establish load order,
absence of duplicates, counter stability, or later link lifetime. Under those
conditions, and assuming four successful distinct pool allocations,
`0x56e610` constructs four members with that same key and `+0xc` initially
zero (`0x56e637–0x56e654`, `0x56d050–0x56d067`,
`0x637dc6–0x637e16`). Their initial `+8` entries are linked into that
owner's `+0x88` list. If the pointers and links remain valid until cleanup,
`0x633fd0` unlinks and returns each nonnull `+8` entry
(`0x633fd4–0x633fee`). These conditions do not establish later behavior for
other resource or object histories.
A separate teardown `0x637e70` walks the same `0x8a4260` list, calls
`0x633fd0` on each entry, and returns each entry to pool `0x8a1d08`
before destroying that pool (`0x637e70–0x637ec2`). Its caller first
invokes `0x60a9a0` (`0x58161b–0x581621`, `0x581683`), which destroys
the parent at `0x890118` when nonnull (`0x60a9f0–0x60aa12`). The
parent destructor invokes element cleanup, so this route orders that
cleanup before the global list teardown. The same `0x60a9a0` call then
destroys the node-list owner at `0x890080` (`0x60aa0a–0x60aa22`); its
`0x5ff6f0` destructor unlinks each node, calls `0x5f44d0`, and frees it
(`0x5ff71d–0x5ff742`). Thus this specific route also frees the parent before
the nodes. A separate list teardown `0x5ff3b0` likewise unlinks, destroys,
and frees its nodes (`0x5ff3b0–0x5ff3de`); its ordering relative to parent
cleanup is not established by this route. Other routes still require their
own lifetime analysis.
The node-list portion of `0x5782b0` calls `0x5f54a0` for each linked
node (`0x5782c5–0x5782df`). For node types 1 and 2, that routine clears
node `+0x8b4` and makes at most three calls to `0x5d80f0` with `ecx`
at node `+0x5c4` (`0x5f54a6–0x5f54ba`, `0x5f54e7–0x5f5567`). The
callee increments that count only when it finds a matching entry and writes
through it to `ecx + 0x2f4 + count*4` (`0x5d80f0–0x5d8138`). On these
calls its indexed writes are confined to node `+0x8b8`, `+0x8bc`, and
`+0x8c0`; the other node types skip the body. This bounds that particular
nested writer, not the other reset and cleanup calls.
The matching entries come from the array at `0x88ff94`, in `0x20`-byte
steps, starting at index 1 and stopping before the count at `0x88ff90`
(`0x5d80fa–0x5d8129`). The mode-eight update passes node `+0x5c4` to
`0x5e7e70`, which reaches `0x5e72e0`; on one path the latter writes 1
to byte `+8` of every pointer in this array (`0x56d2c4–0x56d2ca`,
`0x5e73df–0x5e7403`). Its earlier `0x5e68d0` call can reach `0x5e5890`,
which also writes those bytes around a call to `0x5e0d30`
(`0x5e58b4–0x5e5914`). If the slots still contain the entries selected
by `0x5d80f0`, these writes target those entries; intervening changes to
the count or pointers are not excluded. `0x5e0b40` initializes the
embedded count to zero (`0x5e0b9b`), while a scan of explicit stores to
the same displacements also finds stores in unrelated-looking structures
and cannot exclude adjusted bases or indirect writes. The initialization
and lifetime of the global array itself remain to be established.

A separate scan of the existing linear disassembly for indexed explicit
`mov`, `add`, `or`, `and`, `xor`, `sub`, or `xchg` destinations with a
constant displacement overlapping byte `+0x6d` found three candidates:
`0x5f8048`, `0x6d7673`, and `0x6d807b`. The latter two are inside jump
tables at `0x6d7668` and `0x6d8074`, referenced by the bounded dispatches
at `0x6d731d` and `0x6d7eb9`; linear decoding there is not reliable evidence
of executable stores. This scan
does not cover adjusted bases, other operations, implicit writes, or code
missed by linear decoding, and cannot prove that the manager flag has no
other writer.
Including floating-point stores adds `0x5c6320`, an `fstp` to
`[esp + esi*8 + 0x6c]` in a loop; the index and stack extent must be
considered before treating its effective destination as bounded. The nearby
`0x5c631c` is an `fadd` read, not a store.
The enclosing routine reserves `0x164` bytes (`0x5c5f70`), initializes the
index to zero (`0x5c5f96`), increments it before that store and compares it
with the third argument (`0x5c62e7`, `0x5c6305–0x5c6320`). All 14 direct
calls in the linear disassembly pass 1 or 4 for that argument, for example
`0x5c7128–0x5c7133` and `0x5c7e4b–0x5c7e56`. On those calls the store
uses indices 1 through 1 or 1 through 4 and stays in the stack frame. This
does not exclude indirect calls with different arguments. A byte scan of the
inspected executable finds no file-backed little-endian dword equal to
`0x5c5f70`, so it finds no literal function-pointer entry for that address.
This does not rule out computed addresses, pointers built at runtime, or
other indirect transfers.

On the mode-eight update route, `0x56d1a0` stores its node argument in the
update object (`0x56d1a9–0x56d1b8`). After that call, `0x56e6e0` invokes
`0x56d340` when the update flag was set (`0x56e6e0–0x56e709`). That
routine first replaces the node's `+0x2c` object and may destroy the old
one through its virtual slot 0 (`0x56d344–0x56d34d`,
`0x5eba50–0x5eba53`, `0x5ebb69–0x5ebb73`). It then reads the node's
`+0x1c` backlink and calls `0x5ede10` at backlink `+0x1a0`
(`0x56d356–0x56d361`). The callee writes dwords through that address up
to `+0x2c` (`0x5ede10–0x5ede3e`), hence element `+0x1a0..+0x1cc` if
the backlink still names the intended element. There is no null check at
this call. The preceding replacement and other calls mean this observation
does not by itself establish the backlink's lifetime.

The `0x5eba30` call above receives zero, whose dispatch entry at
`0x5ebbc4` selects `0x5eba6a`. On successful allocations it constructs a
new `0x54`-byte object with vtable `0x7a5ca8` and a separate `0x220`-byte
child with vtable `0x7855d8` (`0x5eba6a–0x5eba90`,
`0x5eb958–0x5eb98f`). The new object's base initializer records the node
at `+4` and initializes its own flag words (`0x40f630–0x40f66d`). Its
vtable's slot 0 is `0x5eb9b0`, which destroys the child through its slot 0
and then frees the outer object when requested (`0x5eb9b0–0x5eba26`);
the constructed child's slot 0 is `0x40cf70`, whose `0x4233d0` destructor
only restores its vtable before optional free. This identifies the freshly
constructed case, not the type or effects of the old object replaced by
this call.

The following `0x5f46a0(node, 0)` can also destroy and replace node
`+0x34`; the override at `0x5f46bb–0x5f46e4` can change the requested
kind before dispatch. If the effective kind is zero and differs from the
old kind, its dispatch constructs a pooled object with vtable `0x7a5bb0`
(`0x5f46ea–0x5f4706`, `0x5f4752–0x5f4777`). That table's slot 0 is
`0x5ea1d0`: it restores the base vtable and returns the object to pool
`0x86b304` (`0x5ea1d0–0x5ea1f1`, `0x401fd0–0x401fd6`). Other dispatch
kinds construct different types at `0x5f4792–0x5f48e9`; the old object's
actual table determines the effects of the earlier virtual call, so the
zero-kind case does not settle that call's effects.

For the other directly constructed `+0x2c` kinds, the outer tables and
slot-0 entries are `0x785230 → 0x41e840`, `0x785518 → 0x425a90`,
`0x785370 → 0x422110`, `0x785428 → 0x422130`, and
`0x784680 → 0x411680` (constructors `0x4266d0`, `0x4299c0`,
`0x4260b0`, `0x426580`, and `0x426650`). Each slot calls its corresponding
body and conditionally frees the outer object. The first body destroys its
child and two embedded members (`0x4184f0–0x418545`); the last destroys
its child (`0x40a1c0–0x40a1f6`). The middle bodies destroy child objects
and reach `0x41be00` (`0x420fd0–0x421019`, `0x41e480–0x41e4d2`,
`0x41e710–0x41e762`). Child tables, intervening table changes and nested
cleanup must still be considered before applying these dispatch cases to a
particular old object.

Those three destructor bodies share `0x41be00`, which invokes slot 0 on
nonnull objects at owner `+0x6fc`, `+0x6f8`, `+0x73c`, and `+0x758`, then
calls `0x4138b0` on owner `+0x54` (`0x41be23–0x41be73`). The latter calls
`0x411740` on the embedded member; that releases an optional allocation
and invokes slot 0 for each of 40 nonnull pointers (`0x4138cd–0x4138db`,
`0x411740–0x411784`). Unlike the previously traced `0x42aa20` path, this
body directly invokes those slot-0 methods; the tables and contents of all
these nested pointers remain relevant to its effects.

On the `0x420500` construction route, owner `+0x73c` is initialized from
`0x579f20(10)`, while `+0x758` is either null for node type 3 or initialized
from `0x579f20(5)` (`0x420685–0x420702`). Both constructed objects have
vtable `0x7a0608`, whose slot 0 is `0x579f00`; its destructor frees its
separately allocated array when it is not inline, then optionally frees the
object (`0x579f20–0x579f70`, `0x579f00–0x579f1b`,
`0x5768e0–0x576903`). The full-disassembly scan of explicit direct stores
to either displacement found these constructor stores and an unrelated
`0x638554` immediate store. It does not cover adjusted bases, aliasing,
other store forms or subsequent virtual changes to these objects.

The controller-kind override at `0x8021ac` is file-backed and initialized to
`-1` in the inspected image. The full linear disassembly has two literal
references, both reads (`0x5f44ac`, `0x5f46bb`); it shows no direct literal
store to that address. Consequently the zero request remains zero while
that initial value persists, but adjusted-base stores, runtime changes and
the old controller's vtable are not resolved by this scan.

The input side of the cleanup-list population uses a different array:
`0x5ed5f0` sets the configuration's `+0x70` pointer to `0x890160`, and
its static initializer constructs 22 records of `0x940` bytes there
(`0x5ed69c`, `0x77edb0–0x77edc6`). `0x5ed900` returns base plus
`index * 0x940` without a visible bounds check (`0x5ed900–0x5ed90f`),
and `0x56d850` uses it before writing each cleanup-list entry
(`0x56d8d0–0x56d8e1`). Thus the initial count sum of eight is within this
input array if its pointer and records remain intact, even though the
separate cleanup-list array has six constructed entries. This does not
establish the counts when that population route actually runs.

The `0x5f00f0` predicate used by the alternate cleanup-list population
returns true if manager byte `+0x21` is nonzero or either signed global
`0x8669f4` or `0x866a14` is positive (`0x5f00f0–0x5f0111`). The manager
at `0x89cf48` is passed to `0x601c80` at `0x4e52cd–0x4e52d2`; after
its entry guard, that routine sets byte `+0x21` to 1
(`0x601c80–0x601cf0`). A separate call at `0x4a015d–0x4a0164` passes the
same manager to `0x5fe2b0`, which clears the byte
(`0x5fe2b0–0x5fe2c1`). The two globals have multiple direct state writers,
including `0x58f476` and `0x58f50a` setting them to 1 and
`0x58c34c` clearing the second. These transitions show why the alternate
branch cannot be decided solely from startup values; their ordering relative
to the cleanup population still needs to be established.

The full linear disassembly shows three direct calls to `0x56d850`.
The call at `0x5f7b3f` requires the destination list to be empty
(`0x5f7b31–0x5f7b3f`). The call at `0x5f94c7` requires either byte
`0x89e7d9` or pointer `0x890104` to be nonzero
(`0x5f94b6–0x5f94c7`). The call at `0x6052f8` additionally checks the
three inputs of `0x5f00f0` and enters only when its byte is zero and both
globals are nonpositive (`0x6052c1–0x6052f8`). Subject to unchanged values
and normal single-threaded execution, that last route therefore reaches
the population with the predicate false. The list contents and mode/count
values at those calls still require their own provenance.

The sole direct caller of `0x605250`, which contains the guarded
`0x6052f8` population call, passes parent `0x890118` and zero at
`0x60a86f–0x60a877` during the surrounding initialization. That caller
checks `0x5f00f0` earlier on one decision branch (`0x60a83b–0x60a850`),
but the later in-function check is the one that directly guards population;
intervening calls prevent assuming the two checks always see the same state.

The `0x5f7b3f` call lies in `0x5f7a00`, which first reads the element's
node and checks its type: it proceeds for type 1 when node-data `+0x900`
is zero, or for type 2 when global `0x802228` is nonzero
(`0x5f7a18–0x5f7a48`). If the element already has an object at `+0x1d8`,
it skips this population call (`0x5f7a48–0x5f7a52`). Otherwise it builds
its helper objects before testing the list and calling population. These
guards narrow that specific entry, without fixing the global counts.

The `0x60a680` initialization route constructs the playback object and
parent, stores them at `0x8650b8` and `0x890118`, and calls `0x5809c0`
repeatedly before the guarded parent initialization at `0x60a877`
(`0x60a6a5–0x60a73c`, `0x60a768–0x60a791`). That polling function can
consume an input log or playback stream (`0x5809c0–0x580a36`,
`0x580bb0–0x580c3a`). This gives concrete intervening work on the route;
it does not establish that these calls alter the three population counts.

The sole direct call to `0x60a680` is in the branch where `eax` is 6 at
`0x57f93c–0x57f952`, immediately after `0x57a650`. That preceding helper
itself reads `0x89e7c0` and makes several calls
(`0x57a65d–0x57a6ac`). Establishing the counts at this call still requires
the earlier transition and those callees; this identifies the entry point
rather than assuming the startup defaults persist.

At the start of `0x57f2d0`, the receiver's first dword is incremented and
the resulting value selects the branches; the call to `0x60a680` is on
value 6 (`0x57f2d0–0x57f31a`, `0x57f93c–0x57f952`). The value-4 branch
walks records up to `0x89e814` and reads each record's car index and type
before it reaches the later scheduled work (`0x57f5b2–0x57f6f0`). The
value-5 branch performs additional resource work (`0x57f71d–0x57f92a`).
These are separate state-machine steps; their presence does not itself
prove that the player and opponent counts retain their initial values.

The dispatch at `0x53fd96` has eleven file-backed jump-table entries at
`0x53fe80`: indices 0 and 1 call `0x53f150`; 2 calls `0x53f690`; 3 calls
`0x53f830`; 4 calls `0x53fa40`; 5 and 10 call `0x53f370`; 8 calls
`0x526830`; 6, 7 and 9 skip these handlers. Values above 10 also skip them.
The index-8 handler directly sets the active opponent count to zero and the
player count to 1 or 2 depending on global `0x850078`
(`0x526830–0x526860`). The initial 1/7/0 counts are written before this
dispatch; a skipped handler does not itself replace them. This classifies
the table, but neither establishes the live dispatch index on the cleanup
route nor excludes later or indirect count changes.

Two direct writers narrow that dispatch index on their shown routes.
`0x4a0b80` cycles through `{0, 1, 2, 3, 10, 4, 8}` with wraparound
(`0x4a0b80–0x4a0c05`). The event-record path at `0x58b0e5–0x58b162`
selects from the same set based on flag bits, or leaves the old value when
none matches. Another route, `0x4b2c00`, directly stores its argument as
the dispatch index when `0x850078` is 8 or `0x200`; its caller at
`0x4b2cfa–0x4b2cfc` can supply 9, one of the skipped entries. Thus the
seven-value cycle does not bound every path. The eventual cleanup counts
still depend on which route runs and on intervening writes.

Both direct `0x53fd30` callers have a subsequent predicate-setting action
on their shown paths. After the call in `0x601c80`, the manager's byte
`+0x21` is set to 1 (`0x601cd9–0x601cf0`). The other call is inside
`0x601d20`; its sole direct caller then sets `0x8669f4` to 3
(`0x601e61–0x601e9e`, `0x58c044–0x58c063`). Either positive input makes
`0x5f00f0` true. The guarded `0x6052f8` path requires all three inputs to
be false or nonpositive, so it cannot use these immediately following
states without an intervening change. For example, `0x5fe2b0` clears the
manager byte, but the globals and counts must also be traced across the
actual transition before assuming that cleanup sees the 1/7/0 values.

On a call with receiver `0x89cf48`, `0x5fe2b0` can clear all three
predicate inputs, not just the manager byte: `0x5838a0` tests the two
globals, and if either is positive the call to `0x58eb70` clears positive
`0x8669f4` through `0x588fb0` and positive `0x866a14` directly
(`0x5fe2b3–0x5fe2c1`, `0x5838a0–0x5838b5`,
`0x58eb70–0x58ebaa`, `0x588fb0–0x589061`). It then clears receiver
`+0x21`. Nonpositive globals already satisfy the predicate's tests. This
provides a concrete route back to a false predicate, subject to the nested
calls and later changes; it does not establish that the saved counts survived
that route or that the guarded cleanup call immediately follows it.

One route to that reset is `0x609360`: if its receiver's byte `+0x11a`
is zero at `0x6096f4`, it calls `0x5fe2b0` on the same receiver
(`0x6096f4–0x609733`). `0x5815c0` first tests `0x5f00f0` and, when true,
calls `0x609360` with receiver `0x89cf48` (`0x5815c0–0x5815d9`). Its
direct callers include `0x5817e3` and `0x5818ee`. The alternate branch at
`0x6096fe` does not take this reset call, so the byte and subsequent state
changes remain necessary to determine the actual cleanup input.

For manager states 3, 4 and 5, `0x609360` computes `+0x11a` from six
child pointers: a child counts only when nonnull, different from manager
`+4`, and its leading state is not 0, 4, 5 or 6
(`0x609389–0x60939e`, `0x609633–0x609674`). A later check can clear the
byte if no such child remains or the manager's `+4` child is absent or
has one of those excluded states (`0x609697–0x6096ed`); the zero result
selects the reset above. `0x5f9790` independently counts the same six
qualifying children, and `0x601d00` sets `+0x11a` according to whether
that count is positive (`0x5f9790–0x5f97c9`, `0x601d00–0x601d0c`).
These are conditional state rules, not a reconstruction of which children
exist during a particular transition.

If the ordinary population loop actually writes eight records, record
indices 6 and 7 would start at `0x864700` and `0x864720`, immediately
after the six constructed records. These addresses overlap other named
storage: `0x57ff10` writes globals at `0x864700`, `0x864704`, `0x864708`,
`0x864710` and `0x864720`, while `0x572340` clears a 24-dword array at
`0x864728` (`0x57ff31–0x57ff7a`, `0x572365–0x572371`). The latter array
is also read and updated at `0x572540–0x5725f2`. This establishes the
address overlap conditional on an eight-record write; the live counts and
the order of those routines still determine whether it happens.
The same `0x57ff10` path calls `0x5ed5f0` on `0x89e7a0` before writing
those globals (`0x57ff3c–0x57ff7a`), so both the 1/7/0 initialization and
the neighboring storage initialization can occur on that path. Its later
calls and the separate population entry points still prevent treating that
observation alone as an eight-record execution.
